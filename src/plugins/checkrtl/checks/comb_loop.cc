// checkrtl rule `combloop`: combinational loops.
//
// The loops themselves are found by the loop analysis (loops.h), which runs
// as its own phase before the clock tracing and annotates the graph.  This
// file turns them into findings.
//
// One loop is one finding.  A bus where every bit has its own identical loop
// (`assign a = ~b; assign b = a;` on vectors) is one finding for the bus.

#include <algorithm>
#include <map>
#include <set>

#include "../check.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

namespace {

struct CombLoopCheck : Check {
	std::vector<Rule> rules() const override { return {{"combloop", "a combinational loop: a signal that depends on itself with no register in between"}}; }
	int phase() const override { return 2; }

	void run(const CheckContext &context, const ModuleGraph &graph, Reporter &reporter) const override
	{
		if (!context.enabled.count("combloop") || context.loops == nullptr)
			return;
		const ModuleLoops *found = context.loops->of(&graph);
		if (found == nullptr)
			return;
		const ModuleLoops &finder = *found;
		const CombGraph *cg = &finder.comb();

		// Loops that go through the same wires, one per bit, are one finding.
		struct Group {
			RTLIL::Wire *wire = nullptr;
			int lo = INT_MAX, hi = INT_MIN, loops = 0;
			size_t signals = 0;
			std::vector<std::string> path;
		};
		std::map<std::string, Group> groups;
		for (auto &component : finder.loops()) {
			// Start from a name the designer wrote, if the loop has one.
			RTLIL::SigBit start_sig;
			CombNode start = component[0];
			std::set<std::string> wires;
			size_t signals = 0;
			for (CombNode v : component) {
				if (!cg->is_net(v))
					continue;
				signals++;
				RTLIL::SigBit sig = finder.best_name(v);
				wires.insert(sig.wire->name.unescape());
				bool better = start_sig.wire == nullptr || (sig.wire->name.isPublic() && !start_sig.wire->name.isPublic());
				if (better)
					start_sig = sig, start = v;
			}
			if (start_sig.wire == nullptr)
				continue;
			std::string key;
			for (auto &name : wires)
				key += name + "\n";
			Group &group = groups[key];
			group.loops++;
			if (group.wire == nullptr || group.wire == start_sig.wire) {
				if (group.wire == nullptr) {
					group.wire = start_sig.wire;
					group.signals = signals;
					for (CombNode v : finder.cycle_through(start, component))
						group.path.push_back(cg->is_net(v) ? std::string(log_signal(finder.best_name(v))) : cg->describe_helper(v));
				}
				group.lo = std::min(group.lo, start_sig.offset);
				group.hi = std::max(group.hi, start_sig.offset);
			}
		}

		for (auto &it : groups) {
			Group &group = it.second;
			std::string path;
			size_t shown = 0;
			for (auto &name : group.path) {
				if (++shown > size_t(std::max(2, context.options.max_pins * 3))) {
					path += " -> ...";
					break;
				}
				path += (path.empty() ? "" : " -> ") + name;
			}
			path += " -> " + group.path.front();
			Finding f{"combloop", "combloop", graph.module(), group.wire, group.lo, group.hi, "", group.path, "", 1, group.hi - group.lo + 1};
			if (group.loops > 1)
				f.text = stringf("%d combinational loops, one per bit, each through %d signal bit%s: %s", group.loops,
						 int(group.signals), group.signals == 1 ? "" : "s", path);
			else
				f.text = stringf("combinational loop through %d signal bit%s: %s", int(group.signals),
						 group.signals == 1 ? "" : "s", path);
			reporter.report(std::move(f));
		}
	}
};

} // namespace

std::unique_ptr<Check> make_comb_loop_check() { return std::make_unique<CombLoopCheck>(); }

} // namespace checkrtl
YOSYS_NAMESPACE_END
