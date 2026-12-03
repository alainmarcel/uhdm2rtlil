// checkrtl rules about how resets are written, after Cummings, Mills and
// Golson, "Asynchronous & Synchronous Reset Design Techniques - Part Deux"
// (SNUG 2003).
//
// `rstglitch`: an asynchronous reset COMPUTED from two or more register
// outputs (`cnt == 9`, `a_q & b_q`).  An asynchronous reset acts on any pulse
// wide enough for a flip-flop to see, and a decode of registers that do not
// switch at the same instant makes such pulses.  A reset that is one register
// output (a reset synchronizer), or one register output combined with inputs,
// has one changing input and does not glitch.  One finding per set of
// registers, with the number of flip-flop bits it resets.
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
				// The register outputs of this module the reset is computed
				// from: back through logic, not through registers.
				std::set<CombNode> sources, seen;
				std::vector<CombNode> todo = {control};
				while (!todo.empty() && seen.size() < 4096) {
					CombNode n = todo.back();
					todo.pop_back();
					if (!seen.insert(n).second)
						continue;
					const std::vector<uint32_t> *regs = seq->regs_driving(n);
					if (regs != nullptr && !regs->empty()) {
						sources.insert(n);
						continue;
					}
					for (auto &in : cg.in(n))
						if (!in.async)
							todo.push_back(in.to);
				}
				if (sources.size() < 2)
					continue;
				std::string from;
				int shown = 0;
				for (CombNode source : sources)
					if (++shown <= 4)
						from += (from.empty() ? "" : ", ") + e.qualified(ci, reset_net_name(g, source));
				if (sources.size() > 4)
					from += stringf(" and %d more", int(sources.size()) - 4);
				Elab::ClockUse &use = e.rstglitch_computed[from];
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

	// --- xctrl ----------------------------------------------------------------
	// A register with no reset and no power-up value that decides what other
	// registers capture (Sutherland, "I'm Still In Love With My X!", DVCon
	// 2013, sections 2.2 and 3).  It is X until it is first written, and an
	// `if` or a `case` on an X takes one branch as if the value were known:
	// the simulation goes on with a definite value where the silicon has an
	// unknown one, and the X that would have shown the problem is gone.
	if (e.wants("xctrl")) {
		auto unreset = [&](uint32_t r) {
			const ModuleSeq::Reg &reg = seq->regs()[r];
			return reg.sync_reset == Elab::none && (reg.async.empty() || reg.async_unreset) && !g.has_init(reg.q);
		};
		std::map<uint32_t, std::pair<uint32_t, size_t>> decides; // unreset register -> (first register it decides, how many)
		for (uint32_t r = 0; r < seq->regs().size(); r++) {
			const ModuleSeq::Reg &reg = seq->regs()[r];
			if (reg.d == Elab::none)
				continue;
			// The conditions of what it captures, then back to registers.
			std::vector<CombNode> todo;
			std::set<CombNode> seen;
			CombNode cur = reg.d;
			for (int steps = 0; steps < 256 && cur != Elab::none; steps++) {
				CombNode next = Elab::none;
				for (auto &arc : cg.in(cur)) {
					if (arc.async)
						continue;
					if (!arc.copy)
						todo.push_back(arc.to);
					else if (arc.to != CombNode(g.net(reg.q)))
						next = arc.to;
				}
				cur = next;
			}
			for (CombNode control : reg.controls)
				if (control != Elab::none)
					todo.push_back(control);
			std::set<uint32_t> found;
			while (!todo.empty() && seen.size() < 2048) {
				CombNode n = todo.back();
				todo.pop_back();
				if (!seen.insert(n).second)
					continue;
				if (const std::vector<uint32_t> *regs = seq->regs_driving(n)) {
					for (uint32_t s : *regs)
						if (s != r && unreset(s))
							found.insert(s);
					continue;
				}
				for (auto &arc : cg.in(n))
					if (!arc.async)
						todo.push_back(arc.to);
			}
			for (uint32_t s : found) {
				auto it = decides.emplace(s, std::make_pair(r, size_t(0))).first;
				it->second.second++;
			}
		}
		for (auto &it : decides) {
			const ModuleSeq::Reg &first = seq->regs()[it.second.first];
			e.add_finding("xctrl", "unreset_control", ci, seq->regs()[it.first].q,
				      stringf("register has no reset and no power-up value, and it decides what %d register bit%s capture%s (%s is the "
					      "first): until it is written it is X, and an `if` or a `case` on it takes a branch as if it were known",
					      int(it.second.second), it.second.second == 1 ? "" : "s", it.second.second == 1 ? "s" : "",
					      Elab::bit_name(g.sigbit(first.q))));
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
}

} // namespace checkrtl
YOSYS_NAMESPACE_END
