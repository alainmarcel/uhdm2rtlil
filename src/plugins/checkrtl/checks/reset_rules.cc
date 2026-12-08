// checkrtl rules about how resets are written, after Cummings, Mills and
// Golson, "Asynchronous & Synchronous Reset Design Techniques - Part Deux"
// (SNUG 2003).
//
// `rstglitch`: an asynchronous reset COMPUTED from two or more register
// outputs (`cnt == 9`, `a_q & b_q`).  An asynchronous reset acts on any pulse
// wide enough for a flip-flop to see, and a decode of registers that do not
// switch at the same instant makes such pulses.  A reset that is one register
// output (a reset synchronizer), or one register output combined with inputs,
// has one changing input and does not glitch as long as the inputs are held
// (a test bypass).  One finding per set of registers, with the number of
// flip-flop bits it resets.  With -all, a reset computed from one register
// output and inputs of the design, or from two or more inputs, is reported
// too (kind `gated`): any logic but a buffer or an inverter on the reset.
//
// `rstmix`: one reset signal used in two ways in a module.
//
//   polarity        the same net resets some flip-flops when it is high and
//                   others when it is low: one of the two groups is in reset
//                   whenever the other is not.
//   sync_and_async  the same net is the asynchronous reset of some flip-flops
//                   and a synchronous reset of others: they leave reset in
//                   different cycles.  With -all only: a design may mean it.
//
// `rstenable`: a register with no reset, written in the clocked block of
// registers that have one (section 3.1 of the paper):
//
//     always_ff @(posedge clk)
//         if (!rst_n) q1 <= '0;
//         else begin q1 <= d; q2 <= q1; end
//
// `q2` is not reset, so it must hold its value while `rst_n` is low: the
// reset becomes the enable of `q2`, which costs a multiplexer per bit and
// puts the reset net, with its fanout, on a data path.  The fix is a block
// of its own for the registers that are not reset.

#include <functional>
#include "../clock_elab.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

using Elab = DesignCdc::Elab;

static std::string reset_net_name(const ModuleGraph &g, CombNode net)
{
	RTLIL::SigBit best;
	for (BitId bit : g.net_bits(NetId(net))) {
		RTLIL::SigBit b = g.sigbit(bit);
		if (best.wire == nullptr || (b.wire->name.isPublic() && !best.wire->name.isPublic()))
			best = b;
	}
	return best.wire == nullptr ? "?" : Elab::bit_name(best);
}

void reset_rules_instance(Elab &e, uint32_t ci)
{
	const ModuleSeq *seq = e.dc.instances_[ci].seq;
	const ModuleGraph &g = seq->graph();
	const CombGraph &cg = seq->comb();

	// --- rstglitch ----------------------------------------------------------
	if (e.wants("rstglitch"))
		for (uint32_t r = 0; r < seq->regs().size(); r++) {
			const ModuleSeq::Reg &reg = seq->regs()[r];
			for (CombNode control : reg.async) {
				if (control == Elab::none)
					continue;
				// The register outputs the reset is computed from: back
				// through logic, not through registers, and up through the
				// input ports of the module (a reset made in the module
				// above for a cell that only has the flops).
				using At = std::pair<uint32_t, CombNode>;
				std::set<At> sources, inputs, seen;
				std::vector<At> todo = {{ci, control}};
				while (!todo.empty() && seen.size() < 4096) {
					At at = todo.back();
					todo.pop_back();
					if (!seen.insert(at).second)
						continue;
					const auto &inst = e.dc.instances_[at.first];
					const ModuleSeq *aseq = inst.seq;
					const ModuleGraph &ag = aseq->graph();
					CombNode n = at.second;
					const std::vector<uint32_t> *regs = aseq->regs_driving(n);
					if (regs != nullptr && !regs->empty()) {
						sources.insert(at);
						continue;
					}
					for (auto &in : aseq->comb().in(n))
						if (!in.async)
							todo.push_back({at.first, in.to});
					if (!aseq->comb().is_net(n))
						continue;
					if (inst.parent < 0) {
						// An input of the design.
						for (BitId bit : ag.net_bits(NetId(n))) {
							RTLIL::SigBit port_bit = ag.sigbit(bit);
							if (port_bit.wire != nullptr && port_bit.wire->port_input && !port_bit.wire->port_output)
								inputs.insert(at);
						}
						continue;
					}
					RTLIL::Cell *cell = e.dc.instances_[inst.parent].seq->insts()[inst.inst].cell;
					for (BitId bit : ag.net_bits(NetId(n))) {
						RTLIL::SigBit port_bit = ag.sigbit(bit);
						if (port_bit.wire == nullptr || !port_bit.wire->port_input || port_bit.wire->port_output ||
						    !cell->hasPort(port_bit.wire->name))
							continue;
						RTLIL::SigSpec actual = cell->getPort(port_bit.wire->name);
						if (port_bit.offset >= actual.size() || actual[port_bit.offset].wire == nullptr)
							continue;
						CombNode above = e.dc.instances_[inst.parent].seq->net_of(actual[port_bit.offset]);
						if (above != Elab::none)
							todo.push_back({uint32_t(inst.parent), above});
					}
				}
				// One register output, or none, combined with inputs of the
				// design: left out unless everything is asked for.
				bool gated = sources.size() < 2;
				if (gated && (!e.report_all || sources.size() + inputs.size() < 2))
					continue;
				std::string from;
				int shown = 0;
				auto name = [&](const At &source) {
					if (++shown <= 4)
						from += (from.empty() ? "" : ", ") +
							e.qualified(source.first, reset_net_name(e.dc.instances_[source.first].seq->graph(), source.second));
				};
				for (auto &source : sources)
					name(source);
				if (gated)
					for (auto &input : inputs)
						name(input);
				size_t count = sources.size() + (gated ? inputs.size() : 0);
				if (count > 4)
					from += stringf(" and %d more", int(count) - 4);
				Elab::ClockUse &use = (gated ? e.rstglitch_gated : e.rstglitch_computed)[from];
				if (use.bits++ == 0) {
					use.instance = ci;
					use.bit = reg.q;
				}
			}
		}

	// --- rstmix -------------------------------------------------------------
	struct Use {
		int first[4] = {-1, -1, -1, -1}; // async high, async low, sync high, sync low: a register
		size_t bits[4] = {0, 0, 0, 0};
	};
	std::map<CombNode, Use> uses;
	auto use = [&](CombNode net, bool async, bool high, uint32_t r) {
		if (net == Elab::none)
			return;
		Use &u = uses[net];
		int slot = (async ? 0 : 2) + (high ? 0 : 1);
		if (u.bits[slot]++ == 0)
			u.first[slot] = int(r);
	};
	for (uint32_t r = 0; r < seq->regs().size(); r++) {
		const ModuleSeq::Reg &reg = seq->regs()[r];
		for (size_t k = 0; k < reg.async.size(); k++)
			use(reg.async[k], true, k < reg.async_high.size() ? reg.async_high[k] : true, r);
		use(reg.sync_reset, false, reg.sync_high, r);
	}
	// A flip-flop with an asynchronous set and an asynchronous reset (Mills,
	// "Yet Another Latch and Gotchas Paper", SNUG 2012, section 5).  The
	// only form synthesis takes, `if (!rstn) q <= 0; else if (!setn) q <= 1;`
	// in a block sensitive to the edges of both, does not simulate like the
	// flop it makes: when the reset is released while the set is still
	// active, no edge runs the block, and `q` stays 0 until the next clock
	// where the flop goes to 1 at once.
	if (e.wants("rstmix")) {
		std::map<std::vector<CombNode>, std::pair<uint32_t, size_t>> pairs; // the controls -> first flop, bits
		for (uint32_t r = 0; r < seq->regs().size(); r++)
			if (seq->regs()[r].set_and_reset) {
				std::vector<CombNode> key = seq->regs()[r].async;
				std::sort(key.begin(), key.end());
				auto it = pairs.emplace(key, std::make_pair(r, size_t(0))).first;
				it->second.second++;
			}
		for (auto &it : pairs) {
			std::string names;
			for (CombNode n : it.first)
				names += (names.empty() ? "" : " and ") + reset_net_name(g, n);
			e.add_finding("rstmix", "set_reset", ci, seq->regs()[it.second.first].q,
				      stringf("%d flip-flop bit%s an asynchronous set and an asynchronous reset (%s): when one is released while "
					      "the other is still active, the flop follows the other at once, and the RTL waits for the next clock; "
					      "this is the first of them",
					      int(it.second.second), it.second.second == 1 ? " has" : "s have", names),
				      {"resets " + names});
		}
	}
	if (e.wants("rstmix"))
		for (auto &it : uses) {
			const Use &u = it.second;
			std::string name = reset_net_name(g, it.first);
			size_t high = u.bits[0] + u.bits[2], low = u.bits[1] + u.bits[3];
			if (high > 0 && low > 0) {
				// On the smaller group: the likelier mistake.
				bool on_high = high <= low;
				int r = on_high ? (u.first[0] >= 0 ? u.first[0] : u.first[2]) : (u.first[1] >= 0 ? u.first[1] : u.first[3]);
				e.add_finding("rstmix", "polarity", ci, seq->regs()[r].q,
					      stringf("reset %s resets %d flip-flop bit%s when it is high and %d when it is low: one group is in "
						      "reset whenever the other is not; this is the first of the smaller group",
						      name, int(high), high == 1 ? "" : "s", int(low)),
					      {"reset " + name});
			}
			size_t async = u.bits[0] + u.bits[1], sync = u.bits[2] + u.bits[3];
			if (async > 0 && sync > 0 && e.report_all) {
				bool on_sync = sync <= async;
				int r = on_sync ? (u.first[2] >= 0 ? u.first[2] : u.first[3]) : (u.first[0] >= 0 ? u.first[0] : u.first[1]);
				e.add_finding("rstmix", "sync_and_async", ci, seq->regs()[r].q,
					      stringf("reset %s is the asynchronous reset of %d flip-flop bit%s and a synchronous reset of %d: they "
						      "leave reset in different cycles; this is the first of the smaller group",
						      name, int(async), async == 1 ? "" : "s", int(sync)),
					      {"reset " + name});
			}
		}

	// --- rststyle -----------------------------------------------------------
	// Reset styles mixed in one module, on different signals (the same signal
	// used two ways is rstmix): asynchronous next to synchronous, active high
	// next to active low.  Cummings, Mills and Golson, "Asynchronous &
	// Synchronous Reset Design Techniques - Part Deux" (SNUG 2003): choose one
	// style and keep it.  A matter of style, so only when the rule is named.
	if (e.wants("rststyle")) {
		struct Group {
			std::set<CombNode> nets;
			size_t bits = 0;
			int first = -1;
		};
		Group group[4]; // async, sync, high, low
		for (auto &it : uses) {
			const Use &u = it.second;
			for (int slot = 0; slot < 4; slot++) {
				if (u.bits[slot] == 0)
					continue;
				for (Group *gr : {&group[slot < 2 ? 0 : 1], &group[2 + slot % 2]}) {
					gr->nets.insert(it.first);
					gr->bits += u.bits[slot];
					if (gr->first < 0)
						gr->first = u.first[slot];
				}
			}
		}
		auto names = [&](const Group &gr) {
			std::string text;
			int shown = 0;
			for (CombNode n : gr.nets)
				if (++shown <= 3)
					text += (text.empty() ? "" : ", ") + reset_net_name(g, n);
			if (gr.nets.size() > 3)
				text += stringf(" and %d more", int(gr.nets.size()) - 3);
			return text;
		};
		auto mixed = [&](const Group &a, const Group &b, const char *kind, const char *what_a, const char *what_b) {
			// The same signal on both sides is what rstmix reports.
			bool distinct = false;
			for (CombNode n : a.nets)
				distinct = distinct || !b.nets.count(n);
			for (CombNode n : b.nets)
				distinct = distinct || !a.nets.count(n);
			if (a.bits == 0 || b.bits == 0 || !distinct)
				return;
			const Group &small = a.bits <= b.bits ? a : b;
			e.add_finding("rststyle", kind, ci, seq->regs()[small.first].q,
				      stringf("module has %d flip-flop bit%s with %s reset (%s) and %d with %s reset (%s): one style per "
					      "module is easier to constrain, to verify and to test; this is the first of the smaller group",
					      int(a.bits), a.bits == 1 ? "" : "s", what_a, names(a), int(b.bits), what_b, names(b)),
				      {std::string(what_a) + " " + names(a), std::string(what_b) + " " + names(b)});
		};
		mixed(group[0], group[1], "sync_and_async", "an asynchronous", "a synchronous");
		mixed(group[2], group[3], "polarity", "an active-high", "an active-low");
	}

	// --- clkedge ------------------------------------------------------------
	// Flip-flops on both edges of one clock in a module: the paths between
	// the two groups have half a cycle, and a scan chain through both needs
	// lock-up latches or the negative-edge flops first.  One finding per
	// clock, on the smaller group.
	if (e.wants("clkedge")) {
		struct Edges {
			size_t bits[2] = {0, 0}; // falling, rising
			int first[2] = {-1, -1};
		};
		std::map<CombNode, Edges> by_clock;
		for (uint32_t r = 0; r < seq->regs().size(); r++) {
			const ModuleSeq::Reg &reg = seq->regs()[r];
			if (reg.clock == Elab::none)
				continue;
			Edges &ed = by_clock[reg.clock];
			if (ed.bits[reg.clock_rising]++ == 0)
				ed.first[reg.clock_rising] = int(r);
		}
		for (auto &it : by_clock) {
			const Edges &ed = it.second;
			if (ed.bits[0] == 0 || ed.bits[1] == 0)
				continue;
			bool on_falling = ed.bits[0] <= ed.bits[1];
			e.add_finding("clkedge", "both_edges", ci, seq->regs()[ed.first[on_falling ? 0 : 1]].q,
				      stringf("clock %s clocks %d flip-flop bit%s on its rising edge and %d on its falling edge: paths between "
					      "the two groups have half a cycle, and a scan chain through both needs lock-up latches; this is "
					      "the first of the smaller group",
					      reset_net_name(g, it.first), int(ed.bits[1]), ed.bits[1] == 1 ? "" : "s", int(ed.bits[0])),
				      {"clock " + reset_net_name(g, it.first)});
		}
	}

	// --- xctrl ----------------------------------------------------------------
	// A register with no reset and no power-up value that decides what other
	// registers capture (Sutherland, "I'm Still In Love With My X!", DVCon
	// 2013, sections 2.2 and 3).  It is X until it is first written, and an
	// `if` or a `case` on an X takes one branch as if the value were known:
	// the simulation goes on with a definite value where the silicon has an
	// unknown one, and the X that would have shown the problem is gone.
	//
	// Kind `unreset_control` is about a register that takes the X.  A design
	// that resets its control registers and not its data registers has
	// thousands of unreset registers that select what another data register
	// captures (the operation of an ALU, the data held in a skid buffer): the
	// X stays in data that a reset `valid` qualifies.  So the register it
	// decides must be one that is reset (a state, a flag), and one that does
	// not capture under an enable computed from reset registers alone
	// (`if (vld_q) state <= op_q ? A : B;`: nothing is captured before `vld_q`
	// says the data is good).  -all reports the others too.  A register the
	// design declares as data, with (* checkrtl_data *) or `-data <pattern>`,
	// is not reported.
	//
	// What decides: the conditions of the block that writes the register and
	// the selects of the multiplexers its data goes through.  The operands of
	// what it captures (`acc <= acc + a_q`) do not decide.
	//
	// `dftnoreset`: every register with no reset and no power-up value, the
	// data registers included.  In test nothing is known of it before the
	// scan chains are loaded, and never when it is not on a chain.
	if (e.wants("xctrl") || e.wants("dftnoreset")) {
		std::set<RTLIL::SigBit> captures_constant;
		for (auto cell : g.module()->cells())
			if (cell->is_builtin_ff() && cell->hasPort(ID::D) && cell->hasPort(ID::Q) && !cell->hasPort(ID::EN) &&
			    !cell->hasPort(ID::E)) {
				RTLIL::SigSpec d = cell->getPort(ID::D), q = cell->getPort(ID::Q);
				for (int i = 0; i < q.size() && i < d.size(); i++)
					if (d[i].wire == nullptr && q[i].wire != nullptr)
						captures_constant.insert(q[i]);
			}
		for (auto &it : g.module()->processes) {
			RTLIL::Process *proc = it.second;
			// What the block assigns: constants only, and one of them
			// whatever the branch taken.
			std::map<RTLIL::SigBit, int> assigned; // 0 not always, 1 always a constant, -1 something else
			std::function<void(const RTLIL::CaseRule *, bool)> walk = [&](const RTLIL::CaseRule *cs, bool root) {
				for (auto &action : cs->actions)
					for (int i = 0; i < action.first.size() && i < action.second.size(); i++) {
						int &state = assigned[action.first[i]];
						if (action.second[i].wire != nullptr)
							state = -1;
						else if (state != -1 && root)
							state = 1;
					}
				for (auto sw : cs->switches)
					for (auto sub : sw->cases)
						walk(sub, false);
			};
			walk(&proc->root_case, true);
			for (auto sync : proc->syncs) {
				if (sync->type != RTLIL::SyncType::STp && sync->type != RTLIL::SyncType::STn)
					continue;
				for (auto &action : sync->actions)
					for (int i = 0; i < action.first.size() && i < action.second.size(); i++) {
						auto found = assigned.find(action.second[i]);
						if (action.first[i].wire != nullptr &&
						    (action.second[i].wire == nullptr || (found != assigned.end() && found->second == 1)))
							captures_constant.insert(action.first[i]);
					}
			}
		}
		auto unreset = [&](uint32_t r) {
			const ModuleSeq::Reg &reg = seq->regs()[r];
			if (reg.sync_reset != Elab::none || !(reg.async.empty() || reg.async_unreset) || g.has_init(reg.q))
				return false;
			// One that captures a constant at every edge (`always_ff
			// @(posedge clk) q <= '0`, a bit tied off the long way) is
			// known after the first clock edge: there is nothing to
			// write before it can be read.
			if (captures_constant.count(g.sigbit(reg.q)))
				return false;
			return true;
		};
		if (e.wants("dftnoreset"))
			for (uint32_t r = 0; r < seq->regs().size(); r++)
				if (unreset(r))
					e.add_finding("dftnoreset", "no_reset", ci, seq->regs()[r].q,
						      "register has no reset and no power-up value: it is unknown until it is first written. In test "
						      "that is until the scan chains are loaded, and for ever when it is not on a chain: what it feeds "
						      "is then X in the patterns");
		if (e.wants("xctrl")) {
		// The registers a net is computed from: is one of them reset, is one
		// of them not?  An enable is `clean` when it comes from reset
		// registers (and inputs) alone: it is known from the reset on.
		std::map<CombNode, int> cones; // 1: a reset register, 2: an unreset one, 4: too large to tell
		auto cone = [&](CombNode start) {
			auto memo = cones.find(start);
			if (memo != cones.end())
				return memo->second;
			int what = 0;
			std::vector<CombNode> todo = {start};
			std::set<CombNode> seen;
			while (!todo.empty()) {
				CombNode n = todo.back();
				todo.pop_back();
				if (!seen.insert(n).second)
					continue;
				if (seen.size() > 2048) {
					what |= 4;
					break;
				}
				if (const std::vector<uint32_t> *regs = seq->regs_driving(n)) {
					for (uint32_t s : *regs)
						what |= unreset(s) ? 2 : 1;
					continue;
				}
				for (auto &arc : cg.in(n))
					if (!arc.async)
						todo.push_back(arc.to);
			}
			return cones[start] = what;
		};
		auto clean = [&](const RTLIL::SigSpec &sig) {
			bool any = false;
			for (auto bit : sig) {
				if (bit.wire == nullptr)
					continue;
				if (cone(seq->net_of(bit)) != 1)
					return false;
				any = true;
			}
			return any;
		};
		// The register captures only under an enable that is known from the
		// reset on: what decides it is not looked at before that enable says so.
		std::map<RTLIL::Process *, std::map<RTLIL::SigBit, bool>> by_process; // target bit -> every capture is qualified
		auto qualified = [&](uint32_t r) {
			const ModuleSeq::Reg &reg = seq->regs()[r];
			RTLIL::SigBit q = g.sigbit(reg.q);
			RTLIL::Process *proc = nullptr;
			for (auto &pin : g.drivers(reg.q))
				if (pin.role == PinRole::ProcAssignLhs)
					proc = g.node(pin.node).process;
			if (proc == nullptr) {
				// A flip-flop cell: its load enables.
				for (size_t i = 0; i < reg.enables && i < reg.controls.size(); i++)
					if (reg.controls[i] != Elab::none && cone(reg.controls[i]) == 1)
						return true;
				return false;
			}
			auto memo = by_process.find(proc);
			if (memo == by_process.end()) {
				memo = by_process.emplace(proc, std::map<RTLIL::SigBit, bool>()).first;
				// What each register of the block is updated from.
				std::map<RTLIL::SigBit, RTLIL::SigBit> next_of; // `$0\q` bit -> `\q` bit
				for (auto sync : proc->syncs)
					if (sync->type == RTLIL::SyncType::STp || sync->type == RTLIL::SyncType::STn)
						for (auto &action : sync->actions)
							for (int i = 0; i < action.first.size() && i < action.second.size(); i++)
								if (action.first[i].wire != nullptr && action.second[i].wire != nullptr)
									next_of[action.second[i]] = action.first[i];
				// `guarded`: a switch above is on a clean signal.  `plain`:
				// no switch above depends on an unreset register.
				std::function<void(const RTLIL::CaseRule *, bool, bool)> walk = [&](const RTLIL::CaseRule *cs, bool guarded, bool plain) {
					for (auto &action : cs->actions)
						for (int i = 0; i < action.first.size() && i < action.second.size(); i++) {
							auto target = next_of.find(action.first[i]);
							if (target == next_of.end())
								continue;
							RTLIL::SigBit value = action.second[i];
							// It keeps its value: not a capture.
							if (value == target->second || value == action.first[i])
								continue;
							// A constant on a path no unreset register decides: its reset.
							bool fine = guarded || (value.wire == nullptr && plain);
							auto state = memo->second.emplace(target->second, true).first;
							state->second = state->second && fine;
						}
					for (auto sw : cs->switches) {
						bool sw_clean = clean(sw->signal), sw_plain = true;
						for (auto bit : sw->signal)
							if (bit.wire != nullptr && (cone(seq->net_of(bit)) & 6) != 0)
								sw_plain = false;
						for (auto sub : sw->cases)
							walk(sub, guarded || sw_clean, plain && sw_plain);
					}
				};
				walk(&proc->root_case, false, true);
			}
			auto state = memo->second.find(q);
			return state != memo->second.end() && state->second;
		};
		// The design says the register is data: (* checkrtl_data *), or -data.
		auto declared_data = [&](uint32_t r) {
			RTLIL::Wire *wire = g.sigbit(seq->regs()[r].q).wire;
			if (wire == nullptr)
				return false;
			for (auto &attr : wire->attributes)
				if (wire->module->twines().unescaped_str(attr.first) == "checkrtl_data" &&
				    ((attr.second.flags & RTLIL::CONST_FLAG_STRING) != 0 || attr.second.as_bool()))
					return true;
			if (e.dc.data_patterns.empty() || !wire->name.isPublic())
				return false;
			std::string name = wire->name.unescape(), module = module_base_name(g.module());
			const std::string &path = e.dc.instances_[ci].path;
			for (auto &pattern : e.dc.data_patterns)
				if (patmatch(pattern.c_str(), name.c_str()) || patmatch(pattern.c_str(), module.c_str()) ||
				    patmatch(pattern.c_str(), (module + "." + name).c_str()) ||
				    patmatch(pattern.c_str(), (path.empty() ? name : path + "." + name).c_str()))
					return true;
			return false;
		};
		// Does `from` decide what `to` is (the select of a multiplexer, the
		// condition of a block), or is `to` computed from it?  A process only
		// moves values, which is a copy arc: any other dependency through
		// one is a condition.
		auto is_condition = [&](CombNode from, CombNode to) {
			if (!cg.is_net(to))
				return true;
			bool by_cell = false;
			for (BitId bit : g.net_bits(NetId(to)))
				for (auto &pin : g.drivers(bit)) {
					const Node &node = g.node(pin.node);
					if (node.kind != NodeKind::Cell)
						continue;
					by_cell = true;
					RTLIL::Cell *cell = node.cell;
					if (!cell->type.in(ID($mux), ID($pmux), ID($bmux), ID($demux)))
						continue;
					for (auto select : cell->getPort(ID::S))
						if (select.wire != nullptr && seq->net_of(select) == from)
							return true;
				}
			return !by_cell;
		};
		std::map<uint32_t, std::pair<uint32_t, size_t>> decides; // unreset register -> (first register it decides, how many)
		for (uint32_t r = 0; r < seq->regs().size(); r++) {
			const ModuleSeq::Reg &reg = seq->regs()[r];
			if (reg.d == Elab::none)
				continue;
			// What it captures, back to the registers: the conditions on the
			// way, and the selects of the multiplexers the data goes through.
			std::vector<CombNode> todo, data = {reg.d};
			std::set<CombNode> seen, walked;
			while (!data.empty() && walked.size() < 2048) {
				CombNode cur = data.back();
				data.pop_back();
				if (!walked.insert(cur).second)
					continue;
				if (cur != reg.d && seq->regs_driving(cur) != nullptr)
					continue;
				for (auto &arc : cg.in(cur)) {
					if (arc.async)
						continue;
					if (arc.copy) {
						if (arc.to != CombNode(g.net(reg.q)))
							data.push_back(arc.to);
						continue;
					}
					// A helper node stands for a cell or a process: its inputs.
					std::vector<CombNode> sources;
					if (cg.is_net(arc.to))
						sources.push_back(arc.to);
					else
						for (auto &in : cg.in(arc.to))
							if (!in.async)
								sources.push_back(in.to);
					for (CombNode source : sources)
						(is_condition(source, cur) ? todo : data).push_back(source);
				}
			}
			for (CombNode control : reg.controls)
				if (control != Elab::none)
					todo.push_back(control);
			std::set<uint32_t> found;
			bool self = false; // its own value is one of the conditions
			while (!todo.empty() && seen.size() < 2048) {
				CombNode n = todo.back();
				todo.pop_back();
				if (!seen.insert(n).second)
					continue;
				if (const std::vector<uint32_t> *regs = seq->regs_driving(n)) {
					for (uint32_t s : *regs)
						if (s != r && unreset(s))
							found.insert(s);
						else if (s == r && unreset(r))
							self = true;
					continue;
				}
				for (auto &arc : cg.in(n))
					if (!arc.async)
						todo.push_back(arc.to);
			}
			// The X is taken by a register that is reset and that captures
			// with no enable known from the reset on.
			if (!found.empty() && (e.report_all || (!unreset(r) && !qualified(r))))
				for (uint32_t s : found) {
					auto it = decides.emplace(s, std::make_pair(r, size_t(0))).first;
					it->second.second++;
				}
			// It decides what it captures itself (`if (!stall) vld <= nxt`
			// with `stall` computed from `vld`): X at power-up, the
			// condition is X, and it never takes a known value.
			if (self)
				e.add_finding("xctrl", "unreset_self", ci, reg.q,
					      "register has no reset and no power-up value, and its own value decides what it captures: it is X at "
					      "power-up, so is the condition, and it can stay X for ever. A 4-state simulation locks up, a 2-state "
					      "one hides it");
		}
		for (auto &it : decides) {
			if (declared_data(it.first))
				continue;
			const ModuleSeq::Reg &first = seq->regs()[it.second.first];
			e.add_finding("xctrl", "unreset_control", ci, seq->regs()[it.first].q,
				      stringf("register has no reset and no power-up value, and it decides what %d register bit%s capture%s (%s is the "
					      "first): until it is written it is X, and an `if` or a `case` on it takes a branch as if it were known",
					      int(it.second.second), it.second.second == 1 ? "" : "s", it.second.second == 1 ? "s" : "",
					      Elab::bit_name(g.sigbit(first.q))));
		}
		}
	}

	// --- rstenable ----------------------------------------------------------
	if (!e.wants("rstenable"))
		return;
	// The resets of the module, by the clock of the registers they reset.
	std::set<std::pair<CombNode, CombNode>> resets; // (clock net, reset net)
	for (auto &reg : seq->regs()) {
		if (reg.sync_reset != Elab::none)
			resets.insert({reg.clock, reg.sync_reset});
		for (CombNode control : reg.async)
			if (control != Elab::none)
				resets.insert({reg.clock, control});
	}
	if (resets.empty())
		return;
	for (uint32_t r = 0; r < seq->regs().size(); r++) {
		const ModuleSeq::Reg &reg = seq->regs()[r];
		if (reg.d == Elab::none || reg.sync_reset != Elab::none || reg.clock == Elab::none)
			continue;
		CombNode own = CombNode(g.net(reg.q));
		// It keeps its value on some path, and a condition of what it
		// captures is made of a reset of its clock and nothing else.
		bool holds = false;
		CombNode found = Elab::none;
		std::function<CombNode(CombNode, int)> only_reset = [&](CombNode n, int depth) -> CombNode {
			if (resets.count({reg.clock, n}))
				return n;
			if (depth == 0 || cg.in(n).empty())
				return Elab::none;
			CombNode which = Elab::none;
			for (auto &in : cg.in(n)) {
				CombNode sub = in.async ? Elab::none : only_reset(in.to, depth - 1);
				if (sub == Elab::none || (which != Elab::none && which != sub))
					return Elab::none;
				which = sub;
			}
			return which;
		};
		for (auto &arc : cg.in(reg.d)) {
			if (arc.copy && arc.to == own)
				holds = true;
			else if (!arc.copy && found == Elab::none)
				found = only_reset(arc.to, 3);
		}
		// With asynchronous controls: only when none of them gives it a
		// value (the same thing written with `or negedge rst_n`).
		if (!reg.async.empty()) {
			if (!reg.async_unreset)
				continue;
			holds = true;
			found = reg.async[0];
		}
		if (!holds || found == Elab::none)
			continue;
		std::string name = reset_net_name(g, found);
		e.add_finding("rstenable", "follower", ci, reg.q,
			      stringf("register has no reset and is written in the block that %s resets: it holds its value while the reset is "
				      "active, so the reset is its enable. Give it a block of its own, or a reset",
				      name),
			      {"reset " + name});
	}
}

void reset_rules_finish(Elab &e)
{
	for (auto &it : e.rstglitch_computed)
		e.add_finding("rstglitch", "computed", it.second.instance, it.second.bit,
			      stringf("%d flip-flop bit%s asynchronously reset by a signal computed from the register outputs %s: it can glitch, "
				      "and a glitch resets them; this is the first of them. Register the reset, or make it synchronous",
				      int(it.second.bits), it.second.bits == 1 ? " is" : "s are", it.first),
			      {"computed from " + it.first});
	for (auto &it : e.rstglitch_gated)
		e.add_finding("rstglitch", "gated", it.second.instance, it.second.bit,
			      stringf("%d flip-flop bit%s asynchronously reset by a signal computed from %s: logic on an asynchronous reset "
				      "glitches when two of its inputs change together, and a glitch resets them; this is the first of them. "
				      "Fine when all but one are held while the design runs (a test bypass)",
				      int(it.second.bits), it.second.bits == 1 ? " is" : "s are", it.first),
			      {"computed from " + it.first});
}

} // namespace checkrtl
YOSYS_NAMESPACE_END
