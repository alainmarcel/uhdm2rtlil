// checkrtl rule `xsource`: places where the design puts `x` on a signal.
//
// An undriven signal is one source of `x` (the `undriven` rule).  The others
// are written in the RTL:
//
//   assign    a procedural assignment of `x` that survives to the end of its
//             block: typically `default: y = 'x;` in a case that does not
//             otherwise cover every value, or a default `'x` before an `if`
//             with no `else`.  An `x` that is always overwritten later in the
//             block is not one.
//   constant  a continuous assignment of `x` (`assign y = 'x;`).
//   cell      an operator with a constant `x` operand (`sel ? a : 'x`).
//
// Simulation shows `x` there; synthesis picks 0 or 1 as it pleases, so the
// two can disagree.  Only signals that can reach something observable are
// reported (liveness.h), and only the designer's own wires.

#include <map>

#include "../check.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

namespace {

struct XSourceCheck : Check {
	std::vector<Rule> rules() const override { return {{"xsource", "an `x` assigned to a signal that can reach an output or a register"}}; }

	// 0, or the way bit `bit` gets `x`: CombGraph::XProcess / XCell, 4 = a
	// constant in a `connect`.
	static int x_kind(const ModuleGraph &graph, const CombGraph &cg, BitId bit)
	{
		int kind = cg.x_source(CombNode(graph.net(bit)));
		// A process writes its variables through temporaries: look at what
		// is copied into any name of this net, two steps back.
		for (BitId name : graph.net_bits(graph.net(bit)))
			for (BitId src : graph.copy_sources(name)) {
				kind |= cg.x_source(CombNode(graph.net(src)));
				for (BitId src2 : graph.copy_sources(src))
					kind |= cg.x_source(CombNode(graph.net(src2)));
			}
		for (BitId name : graph.net_bits(graph.net(bit)))
			for (auto &pin : graph.drivers(name))
				if (pin.role == PinRole::ConnectConst &&
				    graph.module()->connections()[graph.node(pin.node).connect_index].second[pin.offset].data == RTLIL::State::Sx)
					kind |= 4;
		return kind;
	}

	void run(const CheckContext &context, const ModuleGraph &graph, Reporter &reporter) const override
	{
		if (!context.enabled.count("xsource") || context.comb == nullptr)
			return;
		const CombGraph *cg = context.comb->of(&graph);
		if (cg == nullptr)
			return;
		std::vector<Finding> findings;
		for (auto wire : graph.wires()) {
			if (!wire->name.isPublic() || wire->name.unescape().find("$func$") != std::string::npos)
				continue;
			BitId base = graph.wire_base(wire);
			auto kind_of = [&](int i) {
				if (!context.liveness.is_live(graph, base + i) && !context.options.report_all)
					return 0;
				// A net has several names; report it under one: a wire that
				// is not a port if there is one, the first of them otherwise.
				BitId chosen = base + i;
				bool chosen_is_port = wire->port_id > 0;
				for (BitId name : graph.net_bits(graph.net(base + i))) {
					RTLIL::Wire *other = graph.sigbit(name).wire;
					if (!other->name.isPublic())
						continue;
					bool is_port = other->port_id > 0;
					if ((chosen_is_port && !is_port) || (chosen_is_port == is_port && name < chosen))
						chosen = name, chosen_is_port = is_port;
				}
				if (chosen != base + i)
					return 0;
				return x_kind(graph, *cg, base + i);
			};
			// One finding per wire and per way of getting `x`, listing the
			// bits concerned: a table can have one such bit per entry.
			struct Ranges {
				std::vector<std::pair<int, int>> list;
				int bits = 0;
			};
			std::map<int, Ranges> by_kind;
			for (int lo = 0; lo < wire->width;) {
				int kind = kind_of(lo), hi = lo;
				while (hi + 1 < wire->width && kind_of(hi + 1) == kind)
					hi++;
				if (kind != 0) {
					by_kind[kind].list.push_back({lo, hi});
					by_kind[kind].bits += hi - lo + 1;
				}
				lo = hi + 1;
			}
			for (auto &it : by_kind) {
				int kind = it.first;
				const Ranges &ranges = it.second;
				const char *name = kind & CombGraph::XProcess ? "assign" : kind & 4 ? "constant" : "cell";
				const char *how = kind & CombGraph::XProcess ? "a procedural assignment gives it `x` on some path"
						  : kind & 4 ? "it is assigned the constant `x`"
							     : "it is computed by an operator with a constant `x` operand";
				Finding f{"xsource", name, graph.module(), wire, ranges.list.front().first, ranges.list.back().second, how, {}, "", 1, ranges.bits};
				if (ranges.list.size() > 1) {
					std::string where;
					for (size_t i = 0; i < ranges.list.size() && i < 4; i++)
						where += (where.empty() ? "" : ", ") + wire_range_str(wire, ranges.list[i].first, ranges.list[i].second);
					if (ranges.list.size() > 4)
						where += ", ...";
					f.text = stringf("%s, for %d bits in %d places: %s", how, ranges.bits, int(ranges.list.size()), where);
				}
				findings.push_back(std::move(f));
			}
		}
		for (auto &f : group_array_findings(graph, std::move(findings)))
			reporter.report(std::move(f));
	}
};

} // namespace

std::unique_ptr<Check> make_xsource_check() { return std::make_unique<XSourceCheck>(); }

} // namespace checkrtl
YOSYS_NAMESPACE_END
