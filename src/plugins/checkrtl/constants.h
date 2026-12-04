// checkrtl: signals held at a constant (`set_case_analysis`), pushed through
// the design.
//
// A design is analysed in a mode: mission mode has `test_en = 0`,
// `scan_mode = 0`.  Without that, a reset that is muxed with a scan reset
// has two sources, and a clock behind a test mux is two clocks.  The
// constraint file says so with `set_case_analysis 0 [get_ports test_en]`;
// this pass takes those constants and propagates them, before the
// combinational graph is built:
//
//   * through cells, with three values (0, 1, unknown): a mux whose select
//     is known gives its selected input; an AND with a 0 is 0; any cell
//     whose inputs are all known is evaluated;
//   * through `connect`s of a constant, which are constants of the RTL
//     itself and take part in the evaluation;
//   * down into an instance, when every instance of the module gets the same
//     value on that input (the value is kept per module, not per instance);
//   * up out of an instance, for outputs that became constant.
//
// The combinational graph then drops what the constants cut: no arc into a
// constant net, and from a mux with a known select only the arc of the
// selected input.  Every analysis that follows (loops, clock and reset
// tracing, crossings, depth) so sees the design in that mode.
//
// Logic inside always blocks is not evaluated: a constant goes through
// continuous assignments and cells only.  A `case` or `if` on a constant
// signal still keeps only its taken branch (comb_graph.cc).
#ifndef CHECKRTL_CONSTANTS_H
#define CHECKRTL_CONSTANTS_H

#include <unordered_map>
#include <vector>

#include "conn_graph.h"
#include "sdc.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

class DesignConstants {
public:
	// 0, 1, or kUnknown, per net of a module.
	static constexpr uint8_t kUnknown = 2;

	// Resolves the `set_case_analysis` objects of `sdc` in the design and
	// propagates.  What cannot be applied is explained in notes().
	DesignConstants(const DesignGraph &design, const checkrtl_sdc::Sdc &sdc);

	// The values of a module's nets, or nullptr when it has no constant.
	const std::vector<uint8_t> *of(const ModuleGraph *graph) const
	{
		auto it = values_.find(graph);
		return it == values_.end() ? nullptr : &it->second;
	}
	// What an instance has on the input ports of its module, bit by bit in
	// the order of the module's input ports (0, 1 or kUnknown), before
	// the instances of that module are put together; nullptr for a cell
	// that is not an instance of a module of the design.
	const std::vector<uint8_t> *pins_of(const RTLIL::Cell *cell) const
	{
		auto it = cell_pins_.find(cell);
		return it == cell_pins_.end() ? nullptr : &it->second;
	}
	size_t seeds() const { return seeds_; }          // case-analysis bits applied
	size_t constant_nets() const { return nets_; }   // nets that became constant, seeds included
	struct Note {
		std::string object, text;
	};
	const std::vector<Note> &notes() const { return notes_; }
	// Two constants that hold one signal at different values (a test mode
	// pin that the constraint file of another mode ties off): empty when
	// there are none.  Nothing found with both applied means anything.
	const std::string &conflict() const { return conflict_; }

private:
	std::unordered_map<const ModuleGraph *, std::vector<uint8_t>> values_;
	std::unordered_map<const RTLIL::Cell *, std::vector<uint8_t>> cell_pins_;
	size_t seeds_ = 0, nets_ = 0;
	std::vector<Note> notes_;
	std::string conflict_;
};

// A top-level port, or a hierarchical pin / net (`u_a/u_b/x`, `u_a.u_b.x`,
// with an optional `[bit]`), found in the design.  `bits` are the bits of
// the wire it names; `path` the instance path with dots.  Returns nullptr
// when there is no such object; `why` then says what is missing.
const ModuleGraph *find_design_object(const DesignGraph &design, const std::string &name, std::vector<BitId> &bits,
				      std::string &path, std::string &why);

} // namespace checkrtl
YOSYS_NAMESPACE_END

#endif
