// checkrtl: which nets can influence something observable.
//
// A net is LIVE when its value can reach a module output, a register that is
// itself live, a memory write, an assertion or `$display`, or an instance
// input that is live inside the instantiated module.  Everything else is dead
// logic: a value that is computed, or read, and then dropped.
//
// Checks use it to tell an undriven signal that can corrupt a result from one
// that only feeds logic nobody looks at (frontends leave such logic behind,
// for example a comparison on a loop variable after the loop was unrolled).
//
// Liveness is computed per module, children before parents, so an instance
// input is live exactly when the child module's port is.  Inside a module the
// analysis is conservative in one direction only: it may call a dead net live
// (all outputs of a module are assumed to be used by whoever instantiates
// it), never the reverse.

#ifndef CHECKRTL_LIVENESS_H
#define CHECKRTL_LIVENESS_H

#include <unordered_map>
#include <vector>

#include "conn_graph.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

class DesignLiveness {
public:
	explicit DesignLiveness(const DesignGraph &design);

	bool is_live(const ModuleGraph &graph, BitId bit) const { return live_.at(&graph)[graph.net(bit)]; }

private:
	void compute(const DesignGraph &design, const ModuleGraph &graph);

	// Per module, indexed by NetId.
	std::unordered_map<const ModuleGraph *, std::vector<bool>> live_;
};

} // namespace checkrtl
YOSYS_NAMESPACE_END

#endif
