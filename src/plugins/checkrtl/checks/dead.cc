// checkrtl rule `dead`: logic that can have no effect.
//
// `unused` reports signals nothing reads.  This rule reports the pieces of
// design behind them:
//
//   instance  an instance of a module of the design none of whose outputs
//             can reach anything observable (an output of the design, a
//             register that is itself observed, ...).  Whatever is inside is
//             computed for nothing.  Design-level: an output counts as used
//             when it is used anywhere down the line, in any module
//             (liveness.h).  An instance of a module with no output at all
//             (a checker) is not reported.
//   case      a `case` item that can never be taken, because an earlier item
//             of the same `case` already has the same value.
//   constant  (with -all) a branch that can never be taken because the
//             condition is a constant.  Parameterised code is full of them
//             on purpose, hence the option.

#include <set>

#include "../check.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

namespace {

struct DeadCheck : Check {
	std::vector<Rule> rules() const override { return {{"dead", "an instance or a case item that can have no effect"}}; }

	// A wire the branch assigns, to hang the finding on.
	static RTLIL::Wire *assigned_wire(const RTLIL::CaseRule &rule)
	{
		for (auto &action : rule.actions)
			for (auto &chunk : action.first.chunks())
				if (chunk.wire != nullptr)
					return chunk.wire;
		for (auto sw : rule.switches)
			for (auto cs : sw->cases)
				if (RTLIL::Wire *wire = assigned_wire(*cs))
					return wire;
		return nullptr;
	}

	// `$0\q[3:0]` -> the wire `\q`, when there is one.
	static RTLIL::Wire *user_wire(RTLIL::Module *module, RTLIL::Wire *wire)
	{
		if (wire == nullptr || wire->name.isPublic())
			return wire;
		std::string name = wire->name.unescape();
		size_t start = name.find('\\');
		if (start == std::string::npos)
			return wire;
		std::string base = name.substr(start + 1);
		size_t bracket = base.rfind('[');
		if (bracket != std::string::npos && base.back() == ']')
			base = base.substr(0, bracket);
		RTLIL::Wire *found = module->wire(RTLIL::escape_id(base));
		return found != nullptr ? found : wire;
	}

	void walk(const CheckContext &context, RTLIL::Module *module, const RTLIL::CaseRule &rule, Reporter &reporter) const
	{
		for (auto sw : rule.switches) {
			std::set<std::string> earlier;
			bool taken = false; // a constant condition already matched
			for (auto cs : sw->cases) {
				const char *kind = nullptr;
				std::string text;
				bool is_default = cs->compare.empty();
				bool all_duplicate = !is_default, never = !is_default && sw->signal.is_fully_def();
				bool always = false;
				for (auto &value : cs->compare) {
					if (!value.is_fully_def() || !earlier.count(value.as_const().as_string()))
						all_duplicate = false;
					if (!value.is_fully_def() || !sw->signal.is_fully_def() || value == sw->signal)
						never = false;
					if (value.is_fully_def() && sw->signal.is_fully_def() && value == sw->signal)
						always = true;
				}
				if (all_duplicate) {
					kind = "case";
					text = stringf("case item %s can never be taken: an earlier item of the same case has that value",
						       log_signal(cs->compare[0]));
				} else if (context.options.report_all && (never || (taken && sw->signal.is_fully_def()))) {
					kind = "constant";
					text = stringf("branch can never be taken: the condition is the constant %s", log_signal(sw->signal));
				}
				if (kind != nullptr && (!cs->actions.empty() || !cs->switches.empty())) {
					RTLIL::Wire *wire = user_wire(module, assigned_wire(*cs));
					// Not in what a frontend generates (an inlined function):
					// the designer cannot do anything about those.
					if (wire != nullptr && wire->name.isPublic() && wire->name.unescape().find("$func$") == std::string::npos) {
						Finding f{"dead", kind, module, wire, 0, wire->width - 1, text, {}, "", 1, wire->width};
						reporter.report(std::move(f));
					}
				}
				for (auto &value : cs->compare)
					if (value.is_fully_def())
						earlier.insert(value.as_const().as_string());
				taken = taken || always;
				walk(context, module, *cs, reporter);
			}
		}
	}

	void run(const CheckContext &context, const ModuleGraph &graph, Reporter &reporter) const override
	{
		if (!context.enabled.count("dead"))
			return;
		RTLIL::Module *module = graph.module();
		for (auto &it : module->processes)
			walk(context, module, it.second->root_case, reporter);

		for (auto cell : module->cells()) {
			RTLIL::Module *child = module->design->module(cell->type);
			if (child == nullptr || child->get_blackbox_attribute())
				continue;
			int outputs = 0;
			bool live = false;
			RTLIL::Wire *anchor = nullptr, *fallback = nullptr;
			for (auto wire : child->wires())
				if (wire->port_output)
					outputs++;
			for (auto &conn : cell->connections()) {
				RTLIL::Wire *port = child->wire(conn.first);
				if (port == nullptr)
					continue;
				for (auto bit : conn.second) {
					if (bit.wire == nullptr)
						continue;
					if (!port->port_output) {
						if (fallback == nullptr || (bit.wire->name.isPublic() && !fallback->name.isPublic()))
							fallback = bit.wire;
						continue;
					}
					live = live || context.liveness.is_live(graph, graph.bit_id(bit));
					if (anchor == nullptr || (bit.wire->name.isPublic() && !anchor->name.isPublic()))
						anchor = bit.wire;
				}
			}
			if (outputs == 0 || live)
				continue;
			if (anchor == nullptr)
				anchor = fallback;
			if (anchor == nullptr)
				continue;
			std::string name = cell->name.unescape();
			Finding f{"dead", "instance", module, anchor, 0, anchor->width - 1, "", {name}, "", 1, anchor->width};
			f.text = stringf("instance %s (%s): none of its outputs can reach anything observable", name, readable_module_name(child));
			reporter.report(std::move(f));
		}
	}
};

} // namespace

std::unique_ptr<Check> make_dead_check() { return std::make_unique<DeadCheck>(); }

} // namespace checkrtl
YOSYS_NAMESPACE_END
