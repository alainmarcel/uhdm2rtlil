// checkrtl: clock domains, for the whole design.
//
// Clock domain crossing is a property of the design, not of a module: whether
// two clock inputs of a module are the same clock, and which domain a signal
// arriving on an input port was launched from, is decided by everything above
// and around the module.  So the analysis has two layers.
//
// ModuleSeq: what can be said about a module on its own, once.
//   * its REGISTERS: every bit updated on a clock edge, by a process or by a
//     flip-flop cell, and the net that clocks it;
//   * its memories: the clocks that write them, and their read ports;
//   * its child instances;
//   * for any net, the LOCAL ROOTS it comes from when read as a clock: the
//     walk goes back through combinational logic (gating), through a register
//     when the net is the output of one (a divided clock is synchronous to
//     the clock that divides it), and through child instances, and ends on
//     input ports of the module or on nets with no source.
//
// DesignCdc: the design, elaborated.  Every instance, by its path from a top
// module, is analysed in its own context:
//   * its local roots are mapped to GLOBAL roots, up through the port
//     connections of the instances above it and down into the instances
//     below, so two clock pins tied to one clock anywhere in the hierarchy
//     are one domain, and a clock gated or divided in another module is still
//     the domain it was derived from;
//   * every signal gets its LAUNCH DOMAINS: the domains of the registers and
//     memories whose value reaches it through combinational logic, including
//     what arrives on the instance's input ports from the rest of the design;
//   * a register that captures a signal launched from another domain is a
//     CROSSING, unless the capture is a legal synchronizer.
//
// A legal synchronizer is
//   * an instance of a synchronizer module: its name contains `_sync`, or
//     matches a pattern given with `checkrtl -sync-modules <file.json>`.
//     Nothing inside such an instance is reported; or
//   * flip-flops back to back, with no combinational logic between them: the
//     launching flop feeds a first flop of the receiving domain directly, and
//     that one feeds nothing but a second flop of the receiving domain,
//     directly.  "Directly" may go through any number of module ports.
//
// The inputs of a top module come from outside the design and have no domain.

#ifndef CHECKRTL_CLOCK_DOMAINS_H
#define CHECKRTL_CLOCK_DOMAINS_H

#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "comb_graph.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

using DomainId = uint32_t;
const DomainId kNoDomain = DomainId(-1);

// Which modules are trusted to be synchronizers.
struct SyncModules {
	// Shell patterns (`*`, `?`) matched against the module name without its
	// parameter suffix.  A name containing `_sync` always matches.
	std::vector<std::string> patterns;
	bool matches(const RTLIL::Module *module) const;
	// Reads `["name", ...]` or `{"synchronizers": ["name", ...]}`.
	// Returns an error message, empty on success.
	std::string load_json(const std::string &filename);
};

// `$paramod\name\W=8` and `$paramod$<hash>\name` -> `name`.
std::string module_base_name(const RTLIL::Module *module);

class DesignSeq;

// The context-free facts of one module.
class ModuleSeq {
public:
	static const CombNode none = CombNode(-1);

	struct Reg {
		BitId q;
		CombNode d;                     // what it captures; none for a constant
		std::vector<CombNode> controls; // synchronous enable / reset of a flip-flop cell
		CombNode clock;                 // none when the clock could not be identified
	};
	struct Inst {
		RTLIL::Cell *cell;
		const ModuleSeq *child;
		bool is_sync;
	};
	struct MemRead {
		RTLIL::Cell *cell;
		std::string memid;
		CombNode clock; // none for an asynchronous read port
	};
	// Where a clock comes from, as far as this module can tell.
	struct LocalRoot {
		enum Kind {
			Port,     // an input port bit of this module
			Internal, // a net of this module with no source
			Child,    // a root inside a child instance
		} kind;
		BitId bit;           // Port, Internal
		uint32_t inst;       // Child: index into insts()
		uint32_t child_root; // Child: root id in the child's ModuleSeq
	};

	ModuleSeq(const ModuleGraph &graph, const CombGraph &comb, const DesignGraph &design, const DesignSeq &children,
		  const SyncModules &sync_modules);

	const ModuleGraph &graph() const { return graph_; }
	const CombGraph &comb() const { return comb_; }
	const std::vector<Reg> &regs() const { return regs_; }
	const std::vector<Inst> &insts() const { return insts_; }
	const std::vector<MemRead> &mem_reads() const { return mem_reads_; }
	const std::map<std::string, std::vector<CombNode>> &mem_write_clocks() const { return mem_write_clocks_; }
	const std::vector<uint32_t> *regs_capturing(CombNode node) const
	{
		auto it = regs_by_d_.find(node);
		return it == regs_by_d_.end() ? nullptr : &it->second;
	}
	CombNode net_of(const RTLIL::SigBit &bit) const { return bit.wire ? CombNode(graph_.net(graph_.bit_id(bit))) : none; }

	// The local roots of a net read as a clock.  Ids index roots().
	const std::vector<uint32_t> &raw_roots(CombNode net) const;
	const LocalRoot &root(uint32_t id) const { return roots_[id]; }

private:
	uint32_t root_id(LocalRoot::Kind kind, BitId bit, uint32_t inst, uint32_t child_root) const;

	const ModuleGraph &graph_;
	const CombGraph &comb_;
	std::vector<Reg> regs_;
	std::vector<Inst> insts_;
	std::vector<MemRead> mem_reads_;
	std::map<std::string, std::vector<CombNode>> mem_write_clocks_;
	std::unordered_map<CombNode, std::vector<uint32_t>> regs_by_q_, regs_by_d_;
	// Nets driven by an output of a child: (instance, child output bit).
	std::unordered_map<CombNode, std::vector<std::pair<uint32_t, BitId>>> child_outputs_;
	// raw_roots() is computed on demand.
	mutable std::vector<LocalRoot> roots_;
	mutable std::map<std::tuple<int, BitId, uint32_t, uint32_t>, uint32_t> root_ids_;
	mutable std::unordered_map<CombNode, std::vector<uint32_t>> raw_memo_;
	mutable std::set<CombNode> raw_in_progress_;
};

// One ModuleSeq per module, built children first.
class DesignSeq {
public:
	DesignSeq(const DesignGraph &design, const DesignCombGraph &comb, const SyncModules &sync_modules);
	const ModuleSeq *of(const ModuleGraph *graph) const;

private:
	std::unordered_map<const ModuleGraph *, std::unique_ptr<ModuleSeq>> seqs_;
};

struct CdcCrossing {
	enum Kind {
		SingleFlop, // captured directly, but the flop's output is used at once
		Logic,      // captured through combinational logic
		Memory,     // a memory written in one clock, read through a clocked port in another
	};
	Kind kind;
	uint32_t instance;          // index into DesignCdc::instances()
	BitId dest;                 // the capturing register bit (in the instance's module)
	std::vector<DomainId> from; // launch domains other than `to`
	DomainId to;
	std::string source; // a launching register or memory, empty if not found
	std::string why;    // what makes it illegal
};

// The design, elaborated.
class DesignCdc {
public:
	struct Instance {
		const ModuleSeq *seq;
		int parent;       // index of the instance above, -1 for a top module
		uint32_t inst;    // which of the parent's instances this is
		std::string path; // `u_a.u_b`; empty for a top module
		bool trusted;     // a synchronizer module, or inside one
	};

	DesignCdc(const DesignGraph &design, const DesignSeq &seq);

	const std::vector<Instance> &instances() const { return instances_; }
	const std::vector<CdcCrossing> &crossings() const { return crossings_; }
	// Crossings whose capturing register is in `graph`'s module.
	const std::vector<uint32_t> &crossings_in(const ModuleGraph *graph) const;

	size_t num_domains() const { return domains_.size(); }
	// `clk_a`, `u_pll.osc`, or `{clk_a, sel}` for a clock with several roots.
	std::string domain_name(DomainId domain) const;
	size_t domain_register_bits(DomainId domain) const { return domain_bits_[domain]; }
	size_t unknown_clock_bits() const { return unknown_clock_bits_; }

private:
	struct Elab;

	std::vector<Instance> instances_;
	std::vector<std::string> root_names_;
	std::vector<std::vector<uint32_t>> domains_; // sorted global root ids
	std::vector<size_t> domain_bits_;
	std::vector<CdcCrossing> crossings_;
	std::unordered_map<const ModuleGraph *, std::vector<uint32_t>> by_module_;
	std::vector<uint32_t> none_;
	size_t unknown_clock_bits_ = 0;
};

} // namespace checkrtl
YOSYS_NAMESPACE_END

#endif
