// checkrtl: clock domains.
//
// For one module this finds
//
//   * the REGISTERS: every bit updated on a clock edge, by a process or by a
//     flip-flop cell, with the signal that clocks it;
//   * the DOMAIN of each register: the root(s) its clock comes from.  A clock
//     is followed back through gating logic, and through a register when the
//     clock is the output of one (a divided clock is synchronous to the clock
//     that divides it), until module inputs are reached.  `clk & en` and
//     `clk_div2` are both in the domain of `clk`;
//   * the LAUNCH DOMAINS of each signal: the domains of the registers whose
//     outputs reach it through combinational logic.  A memory is storage
//     too: what a read port returns is launched from the clock(s) that write
//     the memory;
//   * the CROSSINGS: a register, or an input of a child instance, that
//     captures a signal launched from another domain, unless the capture is
//     a legal synchronizer.
//
// A legal synchronizer is
//
//   * an instance of a synchronizer module: its name contains `_sync`, or
//     matches a pattern given with `checkrtl -sync-modules <file.json>`; or
//   * flip-flops back to back, with no combinational logic between them: the
//     launching flop feeds a first flop of the receiving domain directly, and
//     that one feeds nothing but a second flop of the receiving domain,
//     directly.
//
// Domains are per module and symbolic: a module's clock inputs are its roots.
// The domains of a child instance are translated into the parent's through
// the instance's port connections, so a crossing between two instances, or
// between the parent and an instance, is found in the parent.  Signals that
// enter a module through an input port have no domain there.

#ifndef CHECKRTL_CLOCK_DOMAINS_H
#define CHECKRTL_CLOCK_DOMAINS_H

#include <map>
#include <memory>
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

// One register bit.
struct RegBit {
	BitId q;
	CombNode d;                     // what it captures; CombNode(-1) for a constant
	std::vector<CombNode> controls; // synchronous enable / reset of a flip-flop cell
	DomainId domain;                // kNoDomain when its clock could not be identified
};

struct InputCapture {
	DomainId domain;   // of the capturing registers, in this module's terms
	bool synchronized; // every capture in that domain is a legal synchronizer
};

struct CdcCrossing {
	enum Kind {
		SingleFlop,    // captured directly, but the flop's output is used at once
		Logic,         // captured through combinational logic
		InstanceInput, // enters a child instance that captures it unsynchronized
		Memory,        // a memory written in one clock, read through a clocked port in another
	};
	Kind kind;
	BitId dest;                 // the register bit, or the bit entering the instance
	std::vector<DomainId> from; // launch domains other than `to`
	DomainId to;
	CombNode source;            // a launching register output, CombNode(-1) if not found
	RTLIL::Cell *instance;      // InstanceInput only
	RTLIL::IdString port;
	std::string why;            // what makes it illegal, for the report
};

class DesignClocks;

class ModuleClocks {
public:
	ModuleClocks(const ModuleGraph &graph, const CombGraph &comb, const DesignGraph &design, const DesignClocks &children,
		     const SyncModules &sync_modules);

	const ModuleGraph &graph() const { return graph_; }
	const std::vector<RegBit> &registers() const { return regs_; }
	size_t num_domains() const { return domains_.size(); }
	// `clk_a`, or `{clk_a, sel}` for a clock with several roots.
	std::string domain_name(DomainId domain) const;
	const std::vector<DomainId> &launch_domains(CombNode node) const { return sets_[launch_[node]]; }
	const std::vector<CdcCrossing> &crossings() const { return crossings_; }
	size_t num_unknown_clock_bits() const { return unknown_clock_bits_; }
	// "memory mem" when the node is the data output of a memory read port;
	// empty otherwise.
	std::string source_label(CombNode node) const
	{
		auto it = source_labels_.find(node);
		return it == source_labels_.end() ? std::string() : it->second;
	}

	// --- what a parent module needs -----------------------------------------
	const std::vector<DomainId> &output_domains(BitId output_bit) const;
	const std::vector<InputCapture> &input_captures(BitId input_bit) const;
	struct Root {
		enum Kind { Port, Internal, Child } kind;
		BitId bit;             // Port: the input port bit.  Internal: a bit of the net
		RTLIL::Cell *cell;     // Child: the instance
		std::string child_name; // Child: the root's name inside the instance
	};
	const std::vector<uint32_t> &domain_roots(DomainId domain) const { return domains_[domain]; }
	const Root &root(uint32_t id) const { return roots_[id]; }
	std::string root_name(uint32_t id) const;

private:
	struct Builder;

	const ModuleGraph &graph_;
	const CombGraph &comb_;
	std::vector<RegBit> regs_;
	std::vector<Root> roots_;
	std::vector<std::vector<uint32_t>> domains_; // sorted root ids
	std::vector<std::vector<DomainId>> sets_;    // interned sets of domains; sets_[0] is empty
	std::vector<uint32_t> launch_;               // per CombNode: index into sets_
	std::vector<CdcCrossing> crossings_;
	std::unordered_map<BitId, std::vector<InputCapture>> input_captures_;
	std::vector<InputCapture> no_captures_;
	std::unordered_map<CombNode, std::string> source_labels_;
	size_t unknown_clock_bits_ = 0;
};

// One ModuleClocks per module, built children first.
class DesignClocks {
public:
	DesignClocks(const DesignGraph &design, const DesignCombGraph &comb, const SyncModules &sync_modules);
	const ModuleClocks *of(const ModuleGraph *graph) const;

private:
	std::unordered_map<const ModuleGraph *, std::unique_ptr<ModuleClocks>> clocks_;
};

} // namespace checkrtl
YOSYS_NAMESPACE_END

#endif
