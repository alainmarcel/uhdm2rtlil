// checkrtl: combinational dependency graph.
//
// An arc A -> B means "the value of B depends on A with no clock edge in
// between".  The nodes are the nets of a ModuleGraph, plus helper nodes that
// stand for a piece of logic when spelling out every input-to-output pair
// would cost too much.
//
// Where the arcs come from:
//
//  * internal cells: Yosys's own per-bit timing arcs (kernel/celledges.h), the
//    same source `check` uses.  Bit 3 of an `$and` output depends on bit 3 of
//    its inputs only; a flip-flop contributes its asynchronous paths only.
//  * processes (`proc` has not run): each assigned bit depends on the bit
//    assigned to it and on every `switch` signal and `case` value that guards
//    the assignment.  An assignment overwritten later in the same branch, or
//    by every branch of a full `switch`, does not count.  A sync rule on a
//    clock edge is a register: no arc.  A process with several edges is a
//    flip-flop with asynchronous controls; its outputs depend on those.
//  * constants: a shift or mux whose amount / select is a constant, or a wire
//    tied to one, picks fixed input bits.
//  * instances: the child module's own input-to-output dependencies, computed
//    first.  An instance of a module that is not in the design has no arcs.
//
// A COPY arc is a process assignment that moves a bit unchanged.  A cycle made
// only of copy arcs (`\q -> $0\q -> \q`) is how RTLIL writes "keep the old
// value": a latch, not a loop.

#ifndef CHECKRTL_COMB_GRAPH_H
#define CHECKRTL_COMB_GRAPH_H

#include <algorithm>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "conn_graph.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

// What kind of storage, if any, a process describes.
struct ProcessTiming {
	// The process has an edge-triggered rule: it is a flip-flop.
	bool clocked = false;
	// The clock, when it could be told apart from the asynchronous controls.
	bool clock_known = false;
	RTLIL::SigBit clock;
	// Asynchronous reset / set: the edges the body tests first, in nested
	// `if`s, the way `proc_arst` recognises them.
	std::vector<RTLIL::SigBit> async_controls;
	// For each of them: asserted high (`posedge rst`) or low (`negedge rst_n`).
	std::vector<bool> async_active_high;
	// What the process does when no asynchronous control is active: the
	// body, past the `if`s that test them.
	const RTLIL::CaseRule *clocked_body = nullptr;
};

ProcessTiming process_timing(const ModuleGraph &graph, const RTLIL::Process *process);

// A NetId, or num_nets() + the index of a helper node.
using CombNode = uint32_t;

class DesignCombGraph;

class CombGraph {
public:
	// Four bytes: a design has hundreds of millions of arcs, each stored
	// twice (out of a node and into one).
	struct Arc {
		uint32_t to : 29; // a CombNode: kMaxNodes per module
		uint32_t copy : 1;
		// The dependency goes through a latch inside a child instance (the
		// enable of a clock-gating cell, for example).
		uint32_t latched : 1;
		// The dependency is the asynchronous control of a register (its
		// reset or set, to its output), here or inside a child instance.
		// Real for a loop, a reset or a glitch; not a path the DATA of
		// one clock takes to a register of another.
		uint32_t async : 1;
	};
	static constexpr size_t kMaxNodes = size_t(1) << 29;

	CombGraph(const ModuleGraph &graph, const DesignGraph &design, const DesignCombGraph &children);

	const ModuleGraph &graph() const { return graph_; }
	size_t num_nodes() const { return out_start_.size() - 1; }
	bool is_net(CombNode node) const { return node < graph_.num_nets(); }
	Range<Arc> out(CombNode node) const
	{
		return Range<Arc>{arcs_.data() + out_start_[node], arcs_.data() + out_start_[node + 1]};
	}
	size_t num_arcs() const { return arcs_.size(); }
	// The arcs INTO a node; `to` is then the node the arc comes from.
	Range<Arc> in(CombNode node) const
	{
		return Range<Arc>{in_arcs_.data() + in_start_[node], in_arcs_.data() + in_start_[node + 1]};
	}
	// The loop a node is on, as annotated by the loop analysis (loops.h):
	// 0 when it is on none, or when that analysis has not run.
	uint32_t loop_of(CombNode node) const { return loop_id_.empty() ? 0 : loop_id_[node]; }
	void set_loop(CombNode node, uint32_t id)
	{
		if (loop_id_.empty())
			loop_id_.assign(num_nodes(), 0);
		loop_id_[node] = id;
	}
	// A net that holds its value: assigned by a combinational process on
	// some paths only (an incomplete `if` or `case`), or by a level-sensitive
	// rule, or the output of a latch cell.
	bool is_latch(CombNode node) const { return !latch_.empty() && latch_[node]; }
	// The net is held at a constant by `set_case_analysis` (constants.h).
	bool is_const(CombNode node) const { return node < const_.size() && const_[node]; }
	// The process that makes a net a latch, when it is one written by a
	// process; nullptr for a latch cell.
	RTLIL::Process *latch_process(CombNode node) const
	{
		auto it = latch_process_.find(node);
		return it == latch_process_.end() ? nullptr : it->second;
	}
	// Where a net can get the value `x` from, other than by being undriven:
	// 1 = an assignment of `x` in a process that survives to the end of the
	// block (a `default: y = 'x`), 2 = a cell with a constant `x` input.
	enum { XProcess = 1, XCell = 2 };
	int x_source(CombNode node) const { return x_source_.empty() ? 0 : x_source_[node]; }
	// The cell or process a helper node stands for.
	std::string describe_helper(CombNode node) const;

	// For a bit of an output port: f(input bit, latched, async) for each bit
	// of an input port it depends on.  `latched`: every path from the input
	// goes through a latch of this module.  `async`: the output only
	// depends on the input through the asynchronous control of a register
	// of this module.
	template <typename F> void for_each_output_dep(BitId output_bit, F f) const
	{
		auto it = output_deps_.find(output_bit);
		if (it == output_deps_.end())
			return;
		auto only = [&](const std::unordered_map<BitId, std::vector<uint32_t>> &table) {
			auto rest = table.find(output_bit);
			return rest == table.end() ? nullptr : &rest->second;
		};
		const std::vector<uint32_t> *latched_only = only(latched_only_deps_), *async_only = only(async_only_deps_);
		for (uint32_t group : it->second) {
			bool latched = latched_only != nullptr && std::binary_search(latched_only->begin(), latched_only->end(), group);
			bool async = async_only != nullptr && std::binary_search(async_only->begin(), async_only->end(), group);
			for (uint32_t k = 0; k < dep_groups_[group].width; k++)
				if (dep_groups_[group].base + k != output_bit)
					f(BitId(dep_groups_[group].base + k), latched, async);
		}
	}
	// The input port bit an output bit is a plain copy of (`assign o = i;`,
	// or a port wired straight through): BitId(-1) when it is anything else.
	BitId output_copy_of(BitId output_bit) const;
	// The two queries above serve the construction of the graphs of the
	// modules that instantiate this one: once every graph of the design is
	// built their tables (one entry per output bit and input bit it depends
	// on) are released.
	void drop_port_deps();

private:
	struct Builder;

	const ModuleGraph &graph_;
	std::vector<uint32_t> out_start_;
	std::vector<Arc> arcs_;
	std::vector<uint32_t> in_start_;
	std::vector<Arc> in_arcs_;
	std::vector<uint32_t> loop_id_; // the one annotation added after construction
	std::vector<bool> latch_;
	std::vector<bool> const_;
	std::vector<uint8_t> x_source_;
	std::unordered_map<CombNode, RTLIL::Process *> latch_process_;
	struct Helper {
		RTLIL::Cell *cell;
		RTLIL::Process *process;
	};
	std::vector<Helper> helpers_;
	// What an output bit depends on, as groups of input bits: one bit, or
	// all the bits of a port.  A module with wide ports has one entry per
	// output bit and port, not per output bit and input bit.
	struct PortDep {
		BitId base;
		uint32_t width;
	};
	std::vector<PortDep> dep_groups_;
	std::unordered_map<BitId, std::vector<uint32_t>> output_deps_; // groups, in increasing order
	std::unordered_map<BitId, BitId> output_copy_of_;
	// Of output_deps_, sorted: the groups that reach the output only
	// through a latch, and only through an asynchronous control.  Most
	// outputs have none.
	std::unordered_map<BitId, std::vector<uint32_t>> latched_only_deps_, async_only_deps_;
};

// One CombGraph per module, built children first.
class DesignCombGraph {
public:
	explicit DesignCombGraph(const DesignGraph &design);
	// nullptr while the module's graph is not built yet, or for a module
	// outside the design graph.
	const CombGraph *of(const ModuleGraph *graph) const;
	// For the loop analysis, which annotates the graphs.
	CombGraph *mutable_of(const ModuleGraph *graph);

private:
	std::unordered_map<const ModuleGraph *, std::unique_ptr<CombGraph>> graphs_;
};

} // namespace checkrtl
YOSYS_NAMESPACE_END

#endif
