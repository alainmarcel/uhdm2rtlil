// checkrtl: which nets can influence something observable.
//
// A net is LIVE when its value can reach an output of a TOP module, a
// register that is itself live, a memory write, an assertion or `$display`,
// or an instance of a module that is not in the design.  Everything else is
// dead logic: a value that is computed, or read, and then dropped.
//
// Checks use it to tell an undriven signal that can corrupt a result from one
// that only feeds logic nobody looks at (frontends leave such logic behind,
// for example a comparison on a loop variable after the loop was unrolled).
//
// Liveness is a property of the design, so it is computed as one fixpoint
// over all modules:
//   * an output of a module is live when the net connected to it is live in
//     at least one instance, or when the module is a top module;
//   * an instance input is live when the port is live inside the module.
// The result is per module, not per instance: a net is live if it is live in
// some instance.  A top module is one no other module instantiates.  A top
// module with no output port is a testbench: the outputs of its instances are
// taken as observed, or nothing in the design would be.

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
	// Per module, indexed by NetId.
	std::unordered_map<const ModuleGraph *, std::vector<bool>> live_;
};

} // namespace checkrtl
YOSYS_NAMESPACE_END

#endif
