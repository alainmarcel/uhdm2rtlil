// checkrtl: combinational loops of the design.
//
// The search follows the classic peeling argument.  Logic that is driven,
// directly or not, only from primary inputs cannot be on a loop; neither can
// logic that only drives primary outputs.  So, on the combinational graph of
// a module (comb_graph.h, where a child instance stands as its own
// input-to-output dependencies, so loops through any number of instances are
// seen in the module where they close):
//
//   1. repeatedly delete every node that has no incoming arc left, and every
//      node that has no outgoing arc left;
//   2. what remains is the loops, plus any logic that sits between two loops;
//   3. the strongly connected components of the remainder are the loops.
//
// Registers are not in the graph, so a path through a flip-flop is cut before
// the peeling starts.  A component whose arcs are all plain copies is RTLIL's
// way of writing "keep the old value" (`\q -> $0\q -> \q`): a latch, not a
// loop, and it is dropped.
//
// The loops are then ANNOTATED on the graph (CombGraph::loop_of), so that the
// analyses that run afterwards know which nodes sit on one.

#ifndef CHECKRTL_LOOPS_H
#define CHECKRTL_LOOPS_H

#include <unordered_map>
#include <vector>

#include "comb_graph.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

// The loops of one module.
class ModuleLoops {
public:
	// Finds the loops of `cg` and annotates it.
	explicit ModuleLoops(CombGraph &cg);

	const CombGraph &comb() const { return cg_; }
	// One sorted list of nodes per loop.  Loop i has id i + 1 on the graph.
	const std::vector<std::vector<CombNode>> &loops() const { return loops_; }
	size_t peeled() const { return peeled_; }

	// The name to show for a net: a name the designer wrote if it has one.
	RTLIL::SigBit best_name(CombNode net) const;
	// One shortest cycle through `start`, staying inside `loop`.
	std::vector<CombNode> cycle_through(CombNode start, const std::vector<CombNode> &loop) const;

private:
	void peel();
	void find_components();
	bool is_loop(std::vector<CombNode> &component) const;

	const CombGraph &cg_;
	const ModuleGraph &graph_;
	std::vector<bool> alive_;
	std::vector<std::vector<CombNode>> loops_;
	size_t peeled_ = 0;
};

class DesignLoops {
public:
	// `comb` is annotated: every node on a loop gets the loop's id.
	DesignLoops(const DesignGraph &design, DesignCombGraph &comb);
	const ModuleLoops *of(const ModuleGraph *graph) const;
	size_t num_loops() const { return num_loops_; }
	size_t num_modules_with_loops() const { return modules_with_loops_; }

private:
	std::unordered_map<const ModuleGraph *, std::unique_ptr<ModuleLoops>> loops_;
	size_t num_loops_ = 0, modules_with_loops_ = 0;
};

} // namespace checkrtl
YOSYS_NAMESPACE_END

#endif
