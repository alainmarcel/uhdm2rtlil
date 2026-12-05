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
//                is dead.  Not when more values are tested than there are
//                states: that is the decode of an index, `table[state]`.
//   unhandled    a state is assigned but no `case` item tests it, and the
//                `case` has no `default` (or an empty one): the machine can
//                get there and
//                nothing says what happens next.  Only reported when every
//                test of the state is a `case` item: with comparisons or
//                wildcards around, the rule cannot tell.
//
// The transitions are then worked out state by state: the processes are
// evaluated with the register held at one state, taking the matching item of
// every `case (state)` (and the right branch of `if (state == S)`) and every
// branch of anything else.  The reset is set aside: the first test of the
// clocked block that only gives the register a constant, or an asynchronous
// one.  What it gives is where the machine starts.
//
//   unreachable  (also) a state is assigned, but only in states the machine
//                cannot reach from its reset or initial state.
//   deadlock     a state the machine can reach and never leaves: no
//                transition goes anywhere else, only a reset gets out.
//   noreset      the state register has no reset and no initial value: the
//                machine starts in a state nobody chose, which may be one
//                that no case item handles.
//
// When a next state cannot be followed to constants (a function call, a
// memory, another register), the machine gets none of these three.
//
// Not recognised: one-hot machines written as `case (1'b1)`, state held in a
// struct field or an array element, and a next state computed by arithmetic
// (a counter is not a state machine here).

#include <algorithm>
#include <map>
#include <set>

#include "../check.h"
#include "../clock_domains.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

namespace {

struct FsmCheck : Check {
	std::vector<Rule> rules() const override { return {{"fsm", "a state that is unreachable, unhandled or never left; a state machine with no reset"}}; }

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


	// ---- the transitions --------------------------------------------------
	// What a wire is given: a constant, another wire, or something that
	// cannot be followed (neither).
	struct Val {
		RTLIL::Wire *wire = nullptr;
		std::string konst;
		bool operator<(const Val &o) const { return wire != o.wire ? wire < o.wire : konst < o.konst; }
	};
	using Env = std::map<RTLIL::Wire *, std::set<Val>>;

	struct Machine {
		RTLIL::Wire *reg = nullptr;
		// A 1-bit wire that is `reg == C` (or `reg != C`).
		std::map<RTLIL::Wire *, std::pair<std::string, bool>> compares;
		// wire -> the processes that give it a value (`sync always`), and from which wire
		std::map<RTLIL::Wire *, std::vector<std::pair<RTLIL::Process *, RTLIL::Wire *>>> drivers;
		std::map<RTLIL::Wire *, std::vector<Val>> connections;
		std::set<const RTLIL::CaseRule *> reset_cases;
		std::map<std::pair<RTLIL::Process *, std::string>, Env> envs;
	};

	static Val val_of(const RTLIL::SigSpec &sig)
	{
		Val v;
		if (sig.is_fully_const()) {
			if (sig.is_fully_def())
				v.konst = sig.as_const().as_string();
		} else if (sig.is_wire()) {
			v.wire = sig.as_wire();
		}
		return v;
	}

	static void assign(const RTLIL::SigSpec &lhs, const RTLIL::SigSpec &rhs, Env &env)
	{
		int pos = 0;
		for (auto &chunk : lhs.chunks()) {
			if (chunk.wire != nullptr) {
				if (chunk.offset == 0 && chunk.width == chunk.wire->width && pos + chunk.width <= rhs.size())
					env[chunk.wire] = {val_of(rhs.extract(pos, chunk.width))};
				else
					env[chunk.wire] = {Val()};
			}
			pos += chunk.width;
		}
	}

	static void merge(Env &into, const Env &from)
	{
		for (auto &it : from)
			into[it.first].insert(it.second.begin(), it.second.end());
	}

	// The value of a switch selector when the register holds `state`; empty
	// when it does not depend on the register alone.
	static std::string selector_value(const Machine &m, const RTLIL::SigSpec &signal, const std::string &state)
	{
		if (!signal.is_wire())
			return "";
		if (signal.as_wire() == m.reg)
			return state;
		auto it = m.compares.find(signal.as_wire());
		if (it == m.compares.end())
			return "";
		return (it->second.first == state) != it->second.second ? "1" : "0";
	}

	// What the wires of a process end up with, the register holding `state`.
	static void eval(const Machine &m, const RTLIL::CaseRule &rule, const std::string &state, Env &env)
	{
		for (auto &action : rule.actions)
			assign(action.first, action.second, env);
		for (auto sw : rule.switches) {
			std::string value = selector_value(m, sw->signal, state);
			Env result;
			bool taken = false; // a case is taken for sure
			for (auto cs : sw->cases) {
				if (m.reset_cases.count(cs))
					continue;
				bool always = cs->compare.empty(), maybe = false;
				for (auto &compare : cs->compare) {
					if (value.empty() || !compare.is_fully_def())
						maybe = true;
					else if (compare.as_const().as_string() == value)
						always = true;
				}
				if (!always && !maybe)
					continue;
				Env branch = env;
				eval(m, *cs, state, branch);
				merge(result, branch);
				if (always) {
					taken = true;
					break;
				}
			}
			if (!taken)
				merge(result, env);
			env = std::move(result);
		}
	}

	static const Env &env_of(Machine &m, RTLIL::Process *proc, const std::string &state)
	{
		auto key = std::make_pair(proc, state);
		auto it = m.envs.find(key);
		if (it == m.envs.end()) {
			Env env;
			eval(m, proc->root_case, state, env);
			it = m.envs.emplace(key, std::move(env)).first;
		}
		return it->second;
	}

	// The constants `val` stands for.  `local` is the process it was found
	// in; `unknown` is set when something cannot be followed.
	static void resolve(Machine &m, const Val &val, const Env *local, const std::string &state, std::set<std::string> &out, bool &unknown,
			    std::set<RTLIL::Wire *> &visiting)
	{
		if (val.wire == nullptr) {
			if (val.konst.empty())
				unknown = true;
			else
				out.insert(val.konst);
			return;
		}
		if (val.wire == m.reg) {
			out.insert(state); // it holds
			return;
		}
		if (!visiting.insert(val.wire).second)
			return;
		auto here = local ? local->find(val.wire) : Env::const_iterator();
		if (local && here != local->end()) {
			for (auto &v : here->second)
				resolve(m, v, local, state, out, unknown, visiting);
		} else if (m.drivers.count(val.wire)) {
			for (auto &driver : m.drivers.at(val.wire)) {
				const Env &env = env_of(m, driver.first, state);
				Val source;
				source.wire = driver.second;
				resolve(m, source, &env, state, out, unknown, visiting);
			}
		} else if (m.connections.count(val.wire)) {
			for (auto &v : m.connections.at(val.wire))
				resolve(m, v, nullptr, state, out, unknown, visiting);
		} else {
			unknown = true;
		}
		visiting.erase(val.wire);
	}

	// True when the netlist of clocks and resets says the register has a
	// reset (it sees the ones of flip-flop cells too).
	static bool has_traced_reset(const CheckContext &context, const ModuleGraph &graph, RTLIL::Wire *reg)
	{
		if (context.cdc == nullptr)
			return false;
		for (auto &instance : context.cdc->instances()) {
			if (&instance.seq->graph() != &graph)
				continue;
			for (auto &r : instance.seq->regs())
				if (graph.sigbit(r.q).wire == reg && (r.sync_reset != ModuleSeq::none || (!r.async.empty() && !r.async_unreset)))
					return true;
			break;
		}
		return false;
	}

	// `unreachable` (by the transitions), `deadlock` and `noreset`.
	template <typename List>
	void graph_findings(const CheckContext &context, const ModuleGraph &graph, Reporter &reporter, const Machine &common, RTLIL::Wire *reg,
			    RTLIL::Wire *next, RTLIL::Process *proc, const std::set<std::string> &states, const std::set<std::string> &level_resets,
			    bool has_init, const std::vector<std::string> &unhandled, List list) const
	{
		RTLIL::Module *module = graph.module();
		if (proc == nullptr || states.size() > 256)
			return;
		Machine m = common;
		m.reg = reg;
		for (auto cell : module->cells()) {
			if (!cell->type.in(ID($eq), ID($ne), ID($eqx), ID($nex)) || !cell->getPort(ID::Y).is_wire())
				continue;
			for (int swap = 0; swap < 2; swap++) {
				RTLIL::SigSpec sig = cell->getPort(swap ? ID::B : ID::A), constant = cell->getPort(swap ? ID::A : ID::B);
				if (!sig.is_wire() || sig.as_wire() != reg || !constant.is_fully_def())
					continue;
				RTLIL::Const value = constant.as_const();
				value.resize(reg->width, RTLIL::State::S0);
				m.compares[cell->getPort(ID::Y).as_wire()] = {value.as_string(), cell->type.in(ID($ne), ID($nex))};
			}
		}
		Val next_val;
		next_val.wire = next;

		// The reset: a first test of the clocked block, on something else
		// than the state, with a branch that only gives the register a
		// constant.
		std::set<std::string> roots = level_resets;
		for (auto sw : proc->root_case.switches) {
			if (!selector_value(m, sw->signal, "?").empty() || sw->cases.size() < 2)
				continue;
			std::vector<const RTLIL::CaseRule *> found;
			std::set<std::string> values;
			for (auto cs : sw->cases) {
				if (!cs->switches.empty())
					continue;
				Env env;
				for (auto &action : cs->actions)
					assign(action.first, action.second, env);
				if (!env.count(next))
					continue;
				std::set<std::string> out;
				std::set<RTLIL::Wire *> visiting;
				bool unknown = false;
				resolve(m, next_val, &env, "", out, unknown, visiting);
				if (unknown || out.empty() || out.count(""))
					continue;
				found.push_back(cs);
				values.insert(out.begin(), out.end());
			}
			if (found.empty() || found.size() == sw->cases.size())
				continue;
			m.reset_cases.insert(found.begin(), found.end());
			roots.insert(values.begin(), values.end());
		}
		auto init = reg->attributes.find(ID::init);
		if (init != reg->attributes.end() && init->second.is_fully_def())
			roots.insert(init->second.as_string());

		auto many = [](size_t n, const char *one, const char *several) { return n == 1 ? one : several; };
		if (roots.empty() && !has_init && !has_traced_reset(context, graph, reg))
			reporter.report(Finding{"fsm", "noreset", module, reg, 0, reg->width - 1,
						stringf("state machine with %d states has no reset and no initial value: it starts in a state nobody chose",
							int(states.size())),
						{}, "", 1, reg->width});

		// Where each state goes.
		std::map<std::string, std::set<std::string>> to;
		for (auto &state : states) {
			std::set<RTLIL::Wire *> visiting;
			bool unknown = false;
			resolve(m, next_val, &env_of(m, proc, state), state, to[state], unknown, visiting);
			if (unknown || to[state].empty())
				return; // it cannot be followed
		}
		std::set<std::string> reachable;
		if (roots.empty()) {
			reachable = states; // no start known: any of them
		} else {
			std::vector<std::string> stack(roots.begin(), roots.end());
			while (!stack.empty()) {
				std::string state = stack.back();
				stack.pop_back();
				if (!reachable.insert(state).second)
					continue;
				auto it = to.find(state);
				if (it != to.end())
					stack.insert(stack.end(), it->second.begin(), it->second.end());
			}
		}
		std::vector<std::string> unreachable, deadlock;
		for (auto &state : states) {
			if (!reachable.count(state)) {
				unreachable.push_back(state);
				continue;
			}
			bool leaves = false;
			for (auto &other : to[state])
				leaves = leaves || other != state;
			if (!leaves && std::find(unhandled.begin(), unhandled.end(), state) == unhandled.end())
				deadlock.push_back(state);
		}
		std::vector<std::string> starts(roots.begin(), roots.end());
		if (!unreachable.empty())
			reporter.report(Finding{"fsm", "unreachable", module, reg, 0, reg->width - 1,
						stringf("state machine with %d states: %s cannot be reached from the reset state %s: %s only assigned in "
							"states that are never reached",
							int(states.size()), list(unreachable), list(starts), many(unreachable.size(), "it is", "they are")),
						{}, "", 1, reg->width});
		if (!deadlock.empty())
			reporter.report(Finding{"fsm", "deadlock", module, reg, 0, reg->width - 1,
						stringf("state machine with %d states: %s %s no way out: once entered, only a reset leaves %s",
							int(states.size()), list(deadlock), many(deadlock.size(), "has", "have"),
							many(deadlock.size(), "it", "them")),
						{}, "", 1, reg->width});
	}

	void run(const CheckContext &context, const ModuleGraph &graph, Reporter &reporter) const override
	{
		if (!context.enabled.count("fsm"))
			return;
		RTLIL::Module *module = graph.module();
		Values values;
		std::map<RTLIL::Wire *, Tests> tests;
		std::map<RTLIL::Wire *, RTLIL::Wire *> registers; // q -> what it captures
		std::map<RTLIL::Wire *, RTLIL::Process *> clocked;  // q -> the process that captures it
		std::map<RTLIL::Wire *, std::set<std::string>> level_resets; // q -> what a `sync high / low` gives it
		Machine common;
		for (auto &it : module->processes) {
			RTLIL::Process *proc = it.second;
			walk(proc->root_case, values, tests);
			for (auto sync : proc->syncs) {
				bool edge = sync->type == RTLIL::SyncType::STp || sync->type == RTLIL::SyncType::STn || sync->type == RTLIL::SyncType::STe;
				for (auto &action : sync->actions) {
					if (edge) {
						if (action.first.is_wire() && action.second.is_wire() && action.first.as_wire()->width >= 2) {
							registers[action.first.as_wire()] = action.second.as_wire();
							clocked[action.first.as_wire()] = proc;
						}
					} else {
						record(action.first, action.second, values);
						if (action.first.is_wire() && action.second.is_wire())
							common.drivers[action.first.as_wire()].push_back({proc, action.second.as_wire()});
						if ((sync->type == RTLIL::SyncType::ST0 || sync->type == RTLIL::SyncType::ST1) && action.first.is_wire() &&
						    action.second.is_fully_def())
							level_resets[action.first.as_wire()].insert(action.second.as_const().as_string());
					}
				}
			}
		}
		if (registers.empty())
			return;
		for (auto &conn : module->connections()) {
			record(conn.first, conn.second, values);
			Env env;
			assign(conn.first, conn.second, env);
			for (auto &it : env)
				common.connections[it.first].insert(common.connections[it.first].end(), it.second.begin(), it.second.end());
		}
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
			// More values tested and never assigned than there are states:
			// the register is decoded as an index (`table[state]`, which
			// compares it with every index of the table), not tested state
			// by state.  Those are not states somebody forgot to assign.
			if (unreachable.size() > assigned.size())
				unreachable.clear();
			if (!t.has_default && !t.by_cell)
				for (auto &state : assigned)
					if (!t.constants.count(state))
						unhandled.push_back(state);
			if (!unreachable.empty())
				reporter.report(Finding{"fsm", "unreachable", module, reg, 0, reg->width - 1,
							stringf("state machine with %d states: %s %s tested but never assigned", int(assigned.size()),
								list(unreachable), unreachable.size() == 1 ? "is" : "are"),
							{}, "", 1, reg->width});
			graph_findings(context, graph, reporter, common, reg, it.second, clocked[reg], assigned, level_resets[reg],
				       init != reg->attributes.end(), unhandled, list);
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
