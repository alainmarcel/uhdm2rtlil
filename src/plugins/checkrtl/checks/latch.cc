// checkrtl rule `latch`: inferred latches.
//
// A variable assigned by a combinational block on some paths only keeps its
// old value on the others: synthesis builds a latch for it.  That is almost
// always an oversight (an `if` with no `else`, a `case` with no `default`, a
// variable assigned in one branch and forgotten in another), and the
// combinational graph already knows which bits are in that situation
// (CombGraph::is_latch): the same analysis that keeps "keep the old value"
// from being reported as a combinational loop.
//
// A block written as `always_latch` says the latch is wanted.  Those are left
// out, and shown by `-all` as kind `intended`.  So are latch cells.
//
// Only wires the designer wrote are reported; adjacent bits of a wire that
// latch for the same process are one finding.

#include "../check.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

namespace {

struct LatchCheck : Check {
	std::vector<Rule> rules() const override
	{
		return {{"latch", "a latch inferred from a combinational block that does not assign a variable on every path"}};
	}

	void run(const CheckContext &context, const ModuleGraph &graph, Reporter &reporter) const override
	{
		if (!context.enabled.count("latch") || context.comb == nullptr)
			return;
		const CombGraph *cg = context.comb->of(&graph);
		if (cg == nullptr)
			return;
		for (auto wire : graph.wires()) {
			if (!wire->name.isPublic() || wire->name.unescape().find("$func$") != std::string::npos)
				continue;
			BitId base = graph.wire_base(wire);
			// The process that latches bit i; nullptr when it does not latch
			// (or latches through a cell, which is deliberate).
			auto latch_of = [&](int i) -> RTLIL::Process * {
				CombNode net = CombNode(graph.net(base + i));
				// A variable nothing observes holds nothing: the index of a
				// `for` loop in an always_comb, left behind as a wire once
				// the loop is unrolled.  (`unused` reports it; -all shows
				// it here too.)
				if (!context.options.report_all && !context.liveness.is_live(graph, base + i))
					return nullptr;
				return cg->is_latch(net) ? cg->latch_process(net) : nullptr;
			};
			for (int lo = 0; lo < wire->width;) {
				RTLIL::Process *proc = latch_of(lo);
				int hi = lo;
				while (hi + 1 < wire->width && latch_of(hi + 1) == proc)
					hi++;
				if (proc != nullptr) {
					bool intended = proc->get_bool_attribute(ID::always_latch);
					if (!intended || context.options.report_all) {
						int bits = hi - lo + 1;
						Finding f{"latch", intended ? "intended" : "inferred", graph.module(), wire, lo, hi, "", {}, "", 1, bits};
						std::string name = proc->name.unescape();
						f.pins = {"process " + name};
						f.text = intended ? stringf("latch (%d bit%s), written as always_latch in process %s", bits, bits == 1 ? "" : "s", name)
								  : stringf("latch inferred (%d bit%s): process %s does not assign it on every path", bits,
									    bits == 1 ? "" : "s", name);
						reporter.report(std::move(f));
					}
				}
				lo = hi + 1;
			}
		}
	}
};

} // namespace

std::unique_ptr<Check> make_latch_check() { return std::make_unique<LatchCheck>(); }

} // namespace checkrtl
YOSYS_NAMESPACE_END
