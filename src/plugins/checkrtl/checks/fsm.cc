// checkrtl rule `fsm`: state machines.
//
// A state register is found by what it holds, not by its name: a register of
// two bits or more that is only ever assigned constants (the states) or its
// own value, and that the design compares with constants (a `case (state)`,
// or `state == S`).  The next state may go through other variables on the
// way (`state <= next_state`, with `next_state` set in an `always_comb`).
//
// With the states that are assigned and the states that are tested in hand:
//
//   unreachable  a state is tested (it has a `case` item, or a comparison)
//                but is never assigned, and is not the reset or initial
//                value: the machine cannot get there, and the logic for it
//                is dead.
//   unhandled    a state is assigned but no `case` item tests it, and the
//                `case` has no `default` (or an empty one): the machine can
//                get there and
//                nothing says what happens next.  Only reported when every
//                test of the state is a `case` item: with comparisons or
//                wildcards around, the rule cannot tell.
//
// Not recognised: one-hot machines written as `case (1'b1)`, state held in a
// struct field or an array element, and a next state computed by arithmetic
// (a counter is not a state machine here).

#include <map>
#include <set>

#include "../check.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

namespace {

struct FsmCheck : Check {
	std::vector<Rule> rules() const override { return {{"fsm", "a state that cannot be reached, or that no case item handles"}}; }

	using Values = std::map<RTLIL::Wire *, std::vector<RTLIL::SigSpec>>;

	// Whole-wire assignments: wire -> the values it is given.  A wire that
	// is assigned in part is marked with an empty SigSpec.
	static void record(const RTLIL::SigSpec &lhs, const RTLIL::SigSpec &rhs, Values &values)
	{
		int pos = 0;
		for (auto &chunk : lhs.chunks()) {
			if (chunk.wire != nullptr) {
				if (chunk.offset == 0 && chunk.width == chunk.wire->width && pos + chunk.width <= rhs.size())
					values[chunk.wire].push_back(rhs.extract(pos, chunk.width));
				else
					values[chunk.wire].push_back(RTLIL::SigSpec());
			}
			pos += chunk.width;
		}
	}

	struct Tests {
		std::set<std::string> constants;
		bool has_default = false; // a `default`, or a wildcard item
		bool by_cell = false;     // compared by an operator, not a `case`
		bool any = false;
	};

	static void walk(const RTLIL::CaseRule &rule, Values &values, std::map<RTLIL::Wire *, Tests> &tests)
	{
		for (auto &action : rule.actions)
			record(action.first, action.second, values);
		for (auto sw : rule.switches) {
			RTLIL::Wire *selector = sw->signal.is_wire() ? sw->signal.as_wire() : nullptr;
			if (selector != nullptr) {
				Tests &t = tests[selector];
				t.any = true;
				bool has_default = false;
				for (auto cs : sw->cases) {
					// A `default` that does something.  An empty one is what
					// read_verilog adds to every `case`, and handles nothing.
					if (cs->compare.empty() && (!cs->actions.empty() || !cs->switches.empty()))
						has_default = true;
					for (auto &value : cs->compare) {
						if (value.is_fully_def())
							t.constants.insert(value.as_const().as_string());
						else
							has_default = true; // a wildcard, or a signal
					}
				}
				// `full_case`: the designer says the items cover everything
				t.has_default = t.has_default || has_default || sw->get_bool_attribute(ID::full_case);
			}
			for (auto cs : sw->cases)
				walk(*cs, values, tests);
		}
	}

	// The constants that can end up in `wire`; false when anything else can.
	static bool states(const Values &values, RTLIL::Wire *wire, RTLIL::Wire *reg, std::set<std::string> &out, std::set<RTLIL::Wire *> &seen)
	{
		auto it = values.find(wire);
		if (it == values.end())
			return false;
		if (!seen.insert(wire).second)
			return true;
		for (auto &value : it->second) {
			if (value.size() == 0)
				return false;
			if (value.is_fully_const()) {
				if (value.is_fully_def())
					out.insert(value.as_const().as_string());
				continue; // an `x` state is "any of them"
			}
			if (!value.is_wire())
				return false;
			if (value.as_wire() == reg)
				continue;
			if (!states(values, value.as_wire(), reg, out, seen))
				return false;
		}
		return true;
	}

	void run(const CheckContext &context, const ModuleGraph &graph, Reporter &reporter) const override
	{
		if (!context.enabled.count("fsm"))
			return;
		RTLIL::Module *module = graph.module();
		Values values;
		std::map<RTLIL::Wire *, Tests> tests;
		std::map<RTLIL::Wire *, RTLIL::Wire *> registers; // q -> what it captures
		for (auto &it : module->processes) {
			RTLIL::Process *proc = it.second;
			walk(proc->root_case, values, tests);
			for (auto sync : proc->syncs) {
				bool edge = sync->type == RTLIL::SyncType::STp || sync->type == RTLIL::SyncType::STn || sync->type == RTLIL::SyncType::STe;
				for (auto &action : sync->actions) {
					if (edge) {
						if (action.first.is_wire() && action.second.is_wire() && action.first.as_wire()->width >= 2)
							registers[action.first.as_wire()] = action.second.as_wire();
					} else {
						record(action.first, action.second, values);
					}
				}
			}
		}
		if (registers.empty())
			return;
		for (auto &conn : module->connections())
			record(conn.first, conn.second, values);
		for (auto cell : module->cells()) {
			if (!cell->type.in(ID($eq), ID($ne), ID($eqx), ID($nex)))
				continue;
			for (int swap = 0; swap < 2; swap++) {
				RTLIL::SigSpec sig = cell->getPort(swap ? ID::B : ID::A), constant = cell->getPort(swap ? ID::A : ID::B);
				if (!sig.is_wire() || !constant.is_fully_const())
					continue;
				Tests &t = tests[sig.as_wire()];
				t.any = t.by_cell = true;
				if (constant.is_fully_def()) {
					RTLIL::Const value = constant.as_const();
					value.resize(sig.size(), RTLIL::State::S0);
					t.constants.insert(value.as_string());
				}
			}
		}

		for (auto &it : registers) {
			RTLIL::Wire *reg = it.first;
			if (!reg->name.isPublic())
				continue;
			auto test = tests.find(reg);
			if (test == tests.end() || !test->second.any)
				continue;
			std::set<std::string> assigned;
			std::set<RTLIL::Wire *> seen;
			if (!states(values, it.second, reg, assigned, seen))
				continue;
			auto init = reg->attributes.find(ID::init);
			if (init != reg->attributes.end() && init->second.is_fully_def())
				assigned.insert(init->second.as_string());
			if (assigned.size() < 2)
				continue; // `stuck` territory
			const Tests &t = test->second;
			auto list = [&](const std::vector<std::string> &states) {
				std::string text;
				for (size_t i = 0; i < states.size() && i < 6; i++)
					text += (text.empty() ? "" : ", ") + stringf("%d'b%s", reg->width, states[i]);
				if (states.size() > 6)
					text += stringf(" and %d more", int(states.size()) - 6);
				return text;
			};
			std::vector<std::string> unreachable, unhandled;
			for (auto &state : t.constants)
				if (!assigned.count(state))
					unreachable.push_back(state);
			if (!t.has_default && !t.by_cell)
				for (auto &state : assigned)
					if (!t.constants.count(state))
						unhandled.push_back(state);
			if (!unreachable.empty())
				reporter.report(Finding{"fsm", "unreachable", module, reg, 0, reg->width - 1,
							stringf("state machine with %d states: %s %s tested but never assigned", int(assigned.size()),
								list(unreachable), unreachable.size() == 1 ? "is" : "are"),
							{}, "", 1, reg->width});
			if (!unhandled.empty())
				reporter.report(Finding{"fsm", "unhandled", module, reg, 0, reg->width - 1,
							stringf("state machine with %d states: %s %s assigned but no case item handles %s, and there is no default",
								int(assigned.size()), list(unhandled), unhandled.size() == 1 ? "is" : "are",
								unhandled.size() == 1 ? "it" : "them"),
							{}, "", 1, reg->width});
		}
	}
};

} // namespace

std::unique_ptr<Check> make_fsm_check() { return std::make_unique<FsmCheck>(); }

} // namespace checkrtl
YOSYS_NAMESPACE_END
