// checkrtl: clock-domain analysis.  See clock_domains.h.

#include "clock_elab.h"

#include <algorithm>
#include <fstream>
#include <sstream>

#include "kernel/ff.h"
#include "libs/json11/json11.hpp"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

// ---------------------------------------------------------------------------
// Synchronizer modules
// ---------------------------------------------------------------------------

std::string strip_variant(std::string name)
{
	size_t mark = name.rfind("$variant");
	if (mark != std::string::npos && mark + 8 < name.size() &&
	    std::all_of(name.begin() + mark + 8, name.end(), [](char c) { return isdigit((unsigned char)c); }))
		name.erase(mark);
	return name;
}

std::string module_base_name(const RTLIL::Module *module)
{
	std::string name = strip_variant(module->name.unescape());
	if (name.rfind("$paramod", 0) == 0) {
		size_t start = name.find('\\');
		if (start != std::string::npos) {
			size_t end = name.find('\\', start + 1);
			return name.substr(start + 1, end == std::string::npos ? std::string::npos : end - start - 1);
		}
	}
	return name;
}

bool SyncModules::matches(const RTLIL::Module *module) const
{
	std::string name = module_base_name(module);
	std::string lower = name;
	std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return char(std::tolower(c)); });
	// By name, unless it holds a memory or is a FIFO: `bsg_mem_1rw_sync` is
	// a synchronous RAM and `prim_fifo_sync` a synchronous FIFO, not
	// synchronizers (OpenTitan Earlgrey: what came out of every synchronous
	// FIFO behind an asynchronous one was taken for a synchronized bus).  A
	// pattern of the white list still names it.
	if (lower.find("_sync") != std::string::npos && lower.find("fifo") == std::string::npos) {
		bool memory = !module->memories.empty();
		for (auto cell : const_cast<RTLIL::Module *>(module)->cells())
			memory = memory || cell->type.in(ID($mem), ID($mem_v2), ID($memrd), ID($memrd_v2), ID($memwr), ID($memwr_v2));
		for (auto &proc : module->processes)
			for (auto sync : proc.second->syncs)
				memory = memory || !sync->mem_write_actions.empty();
		if (!memory)
			return true;
	}
	for (auto &pattern : patterns)
		if (patmatch(pattern.c_str(), name.c_str()))
			return true;
	return false;
}

bool SyncModules::is_clock_buffer(const RTLIL::Module *module) const
{
	std::string name = module_base_name(module);
	for (auto &pattern : clock_buffers)
		if (patmatch(pattern.c_str(), name.c_str()))
			return true;
	return false;
}

std::string SyncModules::load_json(const std::string &filename)
{
	std::ifstream in(filename);
	if (!in)
		return "cannot read '" + filename + "'";
	std::stringstream text;
	text << in.rdbuf();
	std::string error;
	json11::Json json = json11::Json::parse(text.str(), error);
	if (!error.empty())
		return filename + ": " + error;
	const json11::Json &list = json.is_object() ? json["synchronizers"] : json;
	if (!list.is_array())
		return filename + ": expected a list of module names, or {\"synchronizers\": [...]}";
	for (auto &item : list.array_items()) {
		if (!item.is_string())
			return filename + ": a module name must be a string";
		patterns.push_back(item.string_value());
	}
	return "";
}

// ---------------------------------------------------------------------------
// One module, on its own
// ---------------------------------------------------------------------------

static bool is_edge(RTLIL::SyncType type)
{
	return type == RTLIL::SyncType::STp || type == RTLIL::SyncType::STn || type == RTLIL::SyncType::STe;
}

ModuleSeq::ModuleSeq(const ModuleGraph &graph, const CombGraph &comb, const DesignGraph &design, const DesignSeq &children,
		     const SyncModules &sync_modules)
	: graph_(graph), comb_(comb)
{
	auto add_reg = [&](const RTLIL::SigBit &q, const RTLIL::SigBit &d, CombNode clock, std::vector<CombNode> controls,
			   const std::vector<CombNode> &async, const std::vector<bool> &async_high) {
		if (q.wire == nullptr)
			return;
		uint32_t index = uint32_t(regs_.size());
		regs_.push_back(Reg{graph_.bit_id(q), net_of(d), std::move(controls), clock, async, async_high});
		const Reg &reg = regs_.back();
		regs_by_q_[net_of(q)].push_back(index);
		if (reg.d != none)
			regs_by_d_[reg.d].push_back(index);
		for (CombNode control : reg.controls)
			if (control != none)
				regs_by_d_[control].push_back(index);
	};

	// `!rst_n` -> `rst_n`, with the level flipped: a reset is named by the
	// signal the designer wrote, not by the inverter in front of the test.
	auto through_inverters = [&](RTLIL::SigBit &bit, bool &high) {
		for (int depth = 0; depth < 8 && bit.wire != nullptr; depth++) {
			RTLIL::Cell *driver = nullptr;
			for (BitId name : graph_.net_bits(graph_.net(graph_.bit_id(bit))))
				for (auto &pin : graph_.drivers(name))
					if (pin.role == PinRole::CellOutput)
						driver = graph_.node(pin.node).cell;
			if (driver == nullptr)
				return;
			RTLIL::SigSpec a = driver->hasPort(ID::A) ? driver->getPort(ID::A) : RTLIL::SigSpec();
			if (driver->type.in(ID($not), ID($logic_not), ID($_NOT_)) && a.size() == 1) {
				high = !high;
				bit = a[0];
			} else if (driver->type.in(ID($reduce_bool), ID($reduce_or), ID($pos)) && a.size() == 1) {
				bit = a[0];
			} else if (driver->type.in(ID($eq), ID($ne)) && a.size() == 1 && driver->getPort(ID::B).is_fully_def() &&
				   driver->getPort(ID::B).size() == 1) {
				// `rst == 1'b0`, `rst != 1'b1`
				if (driver->getPort(ID::B).as_bool() != (driver->type == ID($eq)))
					high = !high;
				bit = a[0];
			} else {
				return;
			}
		}
	};
	// A synchronous reset is the first thing the clocked body tests, with a
	// branch that only gives constants: `if (rst) q <= 0; else ...`.
	// Returns the bits that branch assigns.
	auto find_sync_reset = [&](const RTLIL::CaseRule *body, RTLIL::SigBit &signal, bool &high) {
		std::set<RTLIL::SigBit> targets;
		if (body == nullptr || body->switches.empty())
			return targets;
		const RTLIL::SwitchRule *sw = body->switches[0];
		if (sw->signal.size() != 1 || sw->signal[0].wire == nullptr || sw->cases.size() < 2)
			return targets;
		for (auto cs : sw->cases) {
			if (cs->compare.size() != 1 || !cs->compare[0].is_fully_def() || cs->actions.empty() || !cs->switches.empty())
				continue;
			bool constants = true;
			for (auto &action : cs->actions)
				constants = constants && action.second.is_fully_const();
			if (!constants)
				continue;
			// The other branches must do something else, or it is just a
			// register loaded with a constant.
			bool other = false;
			for (auto alt : sw->cases)
				other = other || (alt != cs && (!alt->actions.empty() || !alt->switches.empty()));
			if (!other)
				continue;
			signal = sw->signal[0];
			high = cs->compare[0].as_bool();
			through_inverters(signal, high);
			for (auto &action : cs->actions)
				for (auto bit : action.first)
					targets.insert(bit);
			return targets;
		}
		return targets;
	};

	// --- registers and memory writes described by processes
	for (auto &it : graph_.module()->processes) {
		RTLIL::Process *proc = it.second;
		ProcessTiming timing = process_timing(graph_, proc);
		if (!timing.clocked)
			continue;
		CombNode clock = timing.clock_known ? net_of(timing.clock) : none;
		std::vector<CombNode> async;
		for (auto &control : timing.async_controls)
			async.push_back(net_of(control));
		RTLIL::SigBit sync_signal;
		bool sync_high = true;
		std::set<RTLIL::SigBit> sync_targets = find_sync_reset(timing.clocked_body, sync_signal, sync_high);
		// What the branches of the asynchronous controls assign: everything
		// outside the clocked body that is not a register keeping its value.
		std::set<RTLIL::SigBit> reset_assigned;
		dict<RTLIL::SigBit, int> reset_values; // next value -> 1: gets a 0, 2: gets a 1
		if (!async.empty() && timing.clocked_body != nullptr) {
			dict<RTLIL::SigBit, RTLIL::SigBit> own; // next value -> the register
			for (auto sync : proc->syncs)
				for (auto &update : sync->actions)
					for (int k = 0; k < std::min(update.first.size(), update.second.size()); k++)
						own[update.second[k]] = update.first[k];
			std::function<void(const RTLIL::CaseRule *)> walk = [&](const RTLIL::CaseRule *rule) {
				if (rule == timing.clocked_body)
					return;
				for (auto &action : rule->actions) {
					int width = std::min(action.first.size(), action.second.size());
					for (int k = 0; k < width; k++) {
						auto it = own.find(action.first[k]);
						// `$0\q = \q` is a hold, not a reset value.
						if (it == own.end() || it->second != action.second[k])
							reset_assigned.insert(action.first[k]);
						if (action.second[k].wire == nullptr && action.second[k].data == RTLIL::State::S0)
							reset_values[action.first[k]] |= 1;
						if (action.second[k].wire == nullptr && action.second[k].data == RTLIL::State::S1)
							reset_values[action.first[k]] |= 2;
					}
				}
				for (auto sw : rule->switches)
					for (auto sub : sw->cases)
						walk(sub);
			};
			walk(&proc->root_case);
		}
		bool first = true;
		for (auto sync : proc->syncs) {
			if (!is_edge(sync->type))
				continue;
			// Every edge rule of a flop lists the same updates: take the first.
			if (first)
				for (auto &action : sync->actions) {
					int width = std::min(action.first.size(), action.second.size());
					for (int k = 0; k < width; k++) {
						add_reg(action.first[k], action.second[k], clock, {}, async, timing.async_active_high);
						if (action.first[k].wire != nullptr && timing.clock_known)
							for (auto edge : proc->syncs)
								if (edge->type == RTLIL::SyncType::STn && edge->signal.size() == 1 && edge->signal[0] == timing.clock)
									regs_.back().clock_rising = false;
						if (action.first[k].wire != nullptr && !async.empty() && timing.clocked_body != nullptr &&
						    !reset_assigned.count(action.second[k]))
							regs_.back().async_unreset = true;
						if (action.first[k].wire != nullptr && async.size() >= 2 && reset_values.count(action.second[k]) &&
						    reset_values.at(action.second[k]) == 3)
							regs_.back().set_and_reset = true;
						if (action.first[k].wire != nullptr && sync_targets.count(action.second[k])) {
							regs_.back().sync_reset = net_of(sync_signal);
							regs_.back().sync_high = sync_high;
						}
					}
				}
			first = false;
			for (auto &memwr : sync->mem_write_actions)
				if (clock != none)
					mem_write_clocks_[graph_.module()->twines().str(memwr.memid)].push_back(clock);
		}
	}

	// --- flip-flop cells, memory ports, instances
	for (auto cell : graph_.module()->cells()) {
		if (cell->is_builtin_ff()) {
			FfData ff(nullptr, cell);
			if (!ff.has_clk || ff.sig_clk.size() != 1)
				continue;
			std::vector<CombNode> controls;
			if (ff.has_ce)
				for (auto bit : ff.sig_ce)
					controls.push_back(net_of(bit));
			if (ff.has_srst)
				for (auto bit : ff.sig_srst)
					controls.push_back(net_of(bit));
			std::vector<CombNode> async;
			std::vector<bool> async_high;
			if (ff.has_arst) {
				async.push_back(net_of(ff.sig_arst[0]));
				async_high.push_back(ff.pol_arst);
			}
			if (ff.has_aload) {
				async.push_back(net_of(ff.sig_aload[0]));
				async_high.push_back(ff.pol_aload);
			}
			for (int k = 0; k < ff.sig_q.size() && k < ff.sig_d.size(); k++) {
				std::vector<CombNode> bit_async = async;
				std::vector<bool> bit_high = async_high;
				if (ff.has_sr) {
					bit_async.push_back(net_of(ff.sig_set[k]));
					bit_high.push_back(ff.pol_set);
					bit_async.push_back(net_of(ff.sig_clr[k]));
					bit_high.push_back(ff.pol_clr);
				}
				add_reg(ff.sig_q[k], ff.sig_d[k], net_of(ff.sig_clk[0]), controls, bit_async, bit_high);
				if (ff.sig_q[k].wire != nullptr && ff.has_ce)
					regs_.back().enables = size_t(ff.sig_ce.size());
				if (ff.sig_q[k].wire != nullptr && ff.has_sr)
					regs_.back().set_and_reset = true;
				if (ff.sig_q[k].wire != nullptr && !ff.pol_clk)
					regs_.back().clock_rising = false;
				if (ff.has_srst && ff.sig_q[k].wire != nullptr) {
					RTLIL::SigBit signal = ff.sig_srst[0];
					bool high = ff.pol_srst;
					through_inverters(signal, high);
					regs_.back().sync_reset = net_of(signal);
					regs_.back().sync_high = high;
				}
			}
			continue;
		}
		bool is_write = cell->type.in(ID($memwr), ID($memwr_v2));
		bool is_read = cell->type.in(ID($memrd), ID($memrd_v2));
		if (is_write || is_read) {
			std::string memid = cell->getParam(ID::MEMID).decode_string();
			bool clocked = cell->getParam(ID::CLK_ENABLE).as_bool() && cell->getPort(ID::CLK).size() == 1;
			CombNode clock = clocked ? net_of(cell->getPort(ID::CLK)[0]) : none;
			if (is_read)
				mem_reads_.push_back({cell, memid, clock});
			else if (clock != none)
				mem_write_clocks_[memid].push_back(clock);
			continue;
		}
		RTLIL::Module *type = design.design()->module(cell->type);
		if (type == nullptr)
			continue;
		const ModuleSeq *child = children.of(design.graph(type));
		if (child == nullptr) {
			// A black box of a vendor library that a clock goes through.
			if (type->get_blackbox_attribute() && sync_modules.is_clock_buffer(type)) {
				std::vector<CombNode> inputs;
				for (auto &conn : cell->connections()) {
					RTLIL::Wire *port = type->wire(conn.first);
					if (port != nullptr && port->port_input && !port->port_output)
						for (auto bit : conn.second)
							if (bit.wire != nullptr)
								inputs.push_back(net_of(bit));
				}
				for (auto &conn : cell->connections()) {
					RTLIL::Wire *port = type->wire(conn.first);
					if (port != nullptr && port->port_output && !port->port_input)
						for (auto bit : conn.second)
							if (bit.wire != nullptr)
								buffer_outputs_[net_of(bit)] = inputs;
				}
			}
			continue;
		}
		uint32_t index = uint32_t(insts_.size());
		insts_.push_back({cell, child, sync_modules.matches(type)});
		for (auto &conn : cell->connections()) {
			RTLIL::Wire *port = type->wire(conn.first);
			if (port == nullptr || !port->port_output)
				continue;
			BitId base = child->graph().wire_base(port);
			for (int i = 0; i < conn.second.size() && i < port->width; i++)
				if (conn.second[i].wire != nullptr)
					child_outputs_[net_of(conn.second[i])].push_back({index, base + i});
		}
	}
}

uint32_t ModuleSeq::root_id(LocalRoot::Kind kind, BitId bit, uint32_t inst, uint32_t child_root) const
{
	auto key = std::make_tuple(int(kind), bit, inst, child_root);
	auto it = root_ids_.find(key);
	if (it != root_ids_.end())
		return it->second;
	roots_.push_back(LocalRoot{kind, bit, inst, child_root});
	return root_ids_[key] = uint32_t(roots_.size() - 1);
}

// Where a net comes from, read as a clock or as a reset: walk back through
// combinational logic and through child instances.  At a register output a
// clock continues from the register's clock (a divided clock), a reset from
// the register's own asynchronous reset (a reset synchronizer), or stops when
// the register has none.
const ModuleSeq::Traced &ModuleSeq::trace(CombNode start, Trace mode) const
{
	static const Traced empty;
	if (start == none)
		return empty;
	int m = int(mode);
	auto memo = trace_memo_[m].find(start);
	if (memo != trace_memo_[m].end())
		return memo->second;
	if (!trace_in_progress_[m].insert(start).second)
		return empty; // depends on itself: no new root on this path
	Traced result;
	// `direct`: the other trace is the same wire seen from further up (a
	// port connection), as opposed to what clocks a register on the way.
	// The three sets are collected unsorted and put in order once, at the
	// end: the walk of a clock-gate enable goes through thousands of
	// registers, and keeping the sets sorted after each one made the walk
	// quadratic (OpenTitan Earlgrey: 20 minutes in this function).  A trace
	// that was already merged adds nothing.
	auto add_all = [](std::vector<uint32_t> &into, const std::vector<uint32_t> &from) { into.insert(into.end(), from.begin(), from.end()); };
	std::set<std::pair<const Traced *, bool>> merged;
	// Behind a latch or not: what was added to the dividers and the roots
	// since the last call is put on one side or the other.
	std::vector<uint32_t> plain_dividers, plain_roots;
	size_t counted_dividers = 0, counted_roots = 0;
	// The sets of a finished trace are sorted (see the end of this function):
	// a linear search here, once per root and per divider of every trace
	// merged, was hours on Caliptra Subsystem.
	auto has = [](const std::vector<uint32_t> *set, uint32_t id) { return set != nullptr && std::binary_search(set->begin(), set->end(), id); };
	auto account = [&](bool latched, const std::vector<uint32_t> *held = nullptr, const std::vector<uint32_t> *latched_roots = nullptr) {
		for (; counted_dividers < result.dividers.size(); counted_dividers++) {
			uint32_t id = result.dividers[counted_dividers];
			(latched || has(held, id) ? result.held : plain_dividers).push_back(id);
		}
		for (; counted_roots < result.roots.size(); counted_roots++) {
			uint32_t id = result.roots[counted_roots];
			(latched || has(latched_roots, id) ? result.latched_roots : plain_roots).push_back(id);
		}
	};
	bool cur_latched = false, force_latched = false;
	auto merge = [&](const Traced &other, bool direct) {
		if (!merged.insert({&other, direct}).second)
			return;
		if (direct)
			add_all(result.direct_roots, other.direct_roots);
		if (merged.count({&other, !direct}))
			return; // its roots and flags are already in
		account(cur_latched);
		add_all(result.roots, other.roots);
		add_all(result.dividers, other.dividers);
		account(cur_latched || force_latched, &other.held, &other.latched_roots);
		result.through_logic = result.through_logic || other.through_logic;
		result.through_loop = result.through_loop || other.through_loop;
		result.logic_then_register = result.logic_then_register || other.logic_then_register;
	};
	bool saw_logic = false; // on this walk, before reaching the current node
	std::set<CombNode> seen = {start}, plain = {start};
	std::vector<CombNode> stack = {start};
	// A node first reached behind a latch is walked again when it is
	// reached without.
	auto push = [&](CombNode to, bool latched) {
		if (!latched ? plain.insert(to).second : !seen.count(to)) {
			seen.insert(to);
			stack.push_back(to);
		}
	};
	while (!stack.empty()) {
		CombNode n = stack.back();
		stack.pop_back();
		account(cur_latched);
		cur_latched = !plain.count(n);
		if (comb_.loop_of(n) != 0)
			result.through_loop = true;
		bool from_child = false;
		if (comb_.is_net(n)) {
			auto q = regs_by_q_.find(n);
			if (q != regs_by_q_.end()) {
				for (uint32_t reg : q->second) {
					if (mode == Trace::Clock) {
						// A divided / generated clock: synchronous to its source.
						add_all(result.dividers, {root_id(LocalRoot::Register, regs_[reg].q, 0, 0)});
						if (saw_logic)
							result.logic_then_register = true;
						merge(trace(regs_[reg].clock, mode), false);
					} else if (regs_[reg].async.empty()) {
						// A reset produced by synchronous logic: its own source.
						add_all(result.roots, {root_id(LocalRoot::Internal, regs_[reg].q, 0, 0)});
						add_all(result.direct_roots, {root_id(LocalRoot::Internal, regs_[reg].q, 0, 0)});
					} else {
						for (CombNode control : regs_[reg].async)
							merge(trace(control, mode), false);
					}
				}
				continue;
			}
			auto outs = child_outputs_.find(n);
			if (outs != child_outputs_.end()) {
				from_child = true;
				for (auto &out : outs->second) {
					const Inst &inst = insts_[out.first];
					const Traced &inner = inst.child->trace(CombNode(inst.child->graph().net(out.second)), mode);
					result.through_logic = result.through_logic || inner.through_logic;
					result.through_loop = result.through_loop || inner.through_loop;
					result.logic_then_register = result.logic_then_register || inner.logic_then_register ||
								     (saw_logic && !inner.dividers.empty());
					account(cur_latched);
					for (uint32_t divider : inner.dividers) {
						uint32_t id = root_id(LocalRoot::Child, 0, out.first, divider);
						add_all(result.dividers, {id});
						(cur_latched || has(&inner.held, divider) ? result.held : plain_dividers).push_back(id);
						counted_dividers = result.dividers.size();
					}
					for (uint32_t child_root : inner.roots) {
						const LocalRoot &r = inst.child->root(child_root);
						bool direct = has(&inner.direct_roots, child_root);
						bool behind = has(&inner.latched_roots, child_root);
						if (r.kind != LocalRoot::Port) {
							account(cur_latched);
							uint32_t id = root_id(LocalRoot::Child, 0, out.first, child_root);
							add_all(result.roots, {id});
							(cur_latched || behind ? result.latched_roots : plain_roots).push_back(id);
							counted_roots = result.roots.size();
							if (direct)
								add_all(result.direct_roots, {root_id(LocalRoot::Child, 0, out.first, child_root)});
							continue;
						}
						// An input of the child: follow what is connected to it.
						RTLIL::SigBit port_bit = inst.child->graph().sigbit(r.bit);
						if (!inst.cell->hasPort(port_bit.wire->name))
							continue;
						const RTLIL::SigSpec &actual = inst.cell->getPort(port_bit.wire->name);
						if (port_bit.offset < actual.size()) {
							force_latched = behind;
							merge(trace(net_of(actual[port_bit.offset]), mode), direct);
							force_latched = false;
						}
					}
				}
			}
		}
		// A net an instance drives was followed inside the instance.  The
		// arcs this module's graph has into it stand for the instance (its
		// outputs as a function of its inputs, the asynchronous reset of a
		// register output included): following them too made every reset
		// of a register on a clock-enable path a root of the clock.
		if (from_child)
			continue;
		// Held at a constant by the constraints: no clock, no reset.
		if (comb_.is_const(n))
			continue;
		Range<CombGraph::Arc> preds = comb_.in(n);
		if (preds.empty()) {
			if (!comb_.is_net(n))
				continue;
			auto buffer = buffer_outputs_.find(n);
			if (buffer != buffer_outputs_.end()) {
				// One input: a buffer, wiring.  More: a gate or a multiplexer.
				if (buffer->second.size() > 1)
					result.through_logic = saw_logic = true;
				for (CombNode in : buffer->second)
					push(in, cur_latched);
				continue;
			}
			// Where the walk ends: a module input, or something with no
			// combinational source (an undriven net, a black box output).
			BitId input = BitId(-1), first = graph_.net_bits(NetId(n))[0];
			bool constant = false;
			for (BitId bit : graph_.net_bits(NetId(n)))
				for (auto &pin : graph_.drivers(bit)) {
					if (pin.role == PinRole::PortInput && input == BitId(-1))
						input = bit;
					constant = constant || pin.role == PinRole::ConnectConst;
				}
			if (input != BitId(-1)) {
				add_all(result.roots, {root_id(LocalRoot::Port, input, 0, 0)});
				add_all(result.direct_roots, {root_id(LocalRoot::Port, input, 0, 0)});
			} else if (!constant) {
				add_all(result.roots, {root_id(LocalRoot::Internal, first, 0, 0)});
				add_all(result.direct_roots, {root_id(LocalRoot::Internal, first, 0, 0)});
			}
			continue;
		}
		for (auto &arc : preds) {
			// A plain copy, or the pass-through of a child, is wiring;
			// anything else on the way is gating.
			if (!arc.copy)
				result.through_logic = saw_logic = true;
			push(arc.to, cur_latched || arc.latched || (comb_.is_net(n) && comb_.is_latch(n)));
		}
	}
	account(cur_latched);
	for (auto set : {&result.roots, &result.dividers, &result.direct_roots, &result.held, &result.latched_roots, &plain_dividers, &plain_roots}) {
		std::sort(set->begin(), set->end());
		set->erase(std::unique(set->begin(), set->end()), set->end());
	}
	auto without = [](std::vector<uint32_t> &set, const std::vector<uint32_t> &minus) {
		set.erase(std::remove_if(set.begin(), set.end(), [&](uint32_t id) { return std::binary_search(minus.begin(), minus.end(), id); }),
			  set.end());
	};
	without(result.held, plain_dividers);
	without(result.latched_roots, plain_roots);
	trace_in_progress_[m].erase(start);
	return trace_memo_[m][start] = result;
}

DesignSeq::DesignSeq(const DesignGraph &design, const DesignCombGraph &comb, const SyncModules &sync_modules)
{
	for (auto graph : design.bottom_up())
		if (const CombGraph *cg = comb.of(graph))
			seqs_[graph] = std::make_unique<ModuleSeq>(*graph, *cg, design, *this, sync_modules);
}

const ModuleSeq *DesignSeq::of(const ModuleGraph *graph) const
{
	auto it = seqs_.find(graph);
	return it == seqs_.end() ? nullptr : it->second.get();
}

// ---------------------------------------------------------------------------
// The design, elaborated
// ---------------------------------------------------------------------------

DesignCdc::DesignCdc(const DesignGraph &design, const DesignSeq &seq) : elab_(std::make_unique<Elab>(*this)) { elab_->trace(design, seq); }

DesignCdc::~DesignCdc() = default;

void DesignCdc::run_rules(const std::set<std::string> &rules, bool all) { elab_->cross(rules, all); }

const std::vector<uint32_t> &DesignCdc::findings_in(const ModuleGraph *graph) const
{
	auto it = by_module_.find(graph);
	return it == by_module_.end() ? none_ : it->second;
}

std::string DesignCdc::domain_name(DomainId id, bool reset) const
{
	if (id == kNoDomain)
		return reset ? "no asynchronous reset" : "?";
	const std::vector<uint32_t> &roots = domains_[reset][id].roots;
	// The constraints name the clocks: `cpu_clk (pll_cpu_clk)`.
	if (!reset && id < sdc_domain_names.size() && !sdc_domain_names[id].empty())
		return sdc_domain_names[id] == root_names_[roots[0]] ? sdc_domain_names[id] : sdc_domain_names[id] + " (" + root_names_[roots[0]] + ")";
	if (roots.size() == 1)
		return root_names_[roots[0]];
	std::string text = "{";
	for (size_t i = 0; i < roots.size(); i++)
		text += (i ? ", " : "") + root_names_[roots[i]];
	return text + "}";
}

} // namespace checkrtl
YOSYS_NAMESPACE_END
