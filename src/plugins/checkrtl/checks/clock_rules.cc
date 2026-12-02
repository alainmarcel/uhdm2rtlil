// checkrtl rules about how clocks are used.
//
// `clkdata`: clocks and data that are mixed up.
//
//   clock_as_data  a register samples a signal that is used as a clock
//                  elsewhere in the same module: the clock is treated as a
//                  value, with no defined relation to the sampling edge.  A
//                  register that divides its own output (`t <= ~t`, with `t`
//                  used as a clock) is not reported.
//   data_as_clock  a clock is COMPUTED from register outputs (`q1 & q2`) and
//                  has no root of its own: unlike a divided clock, which is a
//                  register output taken as it is, it can glitch whenever the
//                  registers do not switch together.  One finding per such
//                  clock, with the number of flip-flop bits it clocks.

#include "../clock_elab.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

namespace {

using Elab = DesignCdc::Elab;

std::string net_name(const ModuleGraph &g, CombNode n)
{
	RTLIL::SigBit best;
	for (BitId bit : g.net_bits(NetId(n))) {
		RTLIL::SigBit sig = g.sigbit(bit);
		if (best.wire == nullptr || (sig.wire->name.isPublic() && !best.wire->name.isPublic()))
			best = sig;
	}
	std::string name = log_signal(best);
	return name.rfind("\\", 0) == 0 ? name.substr(1) : name;
}

} // namespace

void clkdata_instance(Elab &e, uint32_t ci)
{
	const ModuleSeq *seq = e.dc.instances_[ci].seq;
	const ModuleGraph &g = seq->graph();
	const CombGraph &cg = seq->comb();

	// --- clock_as_data ------------------------------------------------------
	// The nets used as a clock in this module.
	std::set<CombNode> clock_nets;
	for (auto &reg : seq->regs())
		if (reg.clock != Elab::none)
			clock_nets.insert(reg.clock);
	for (auto &it : seq->mem_write_clocks())
		for (CombNode clock : it.second)
			clock_nets.insert(clock);
	// One forward pass: every node a clock net reaches through combinational
	// logic, with one such clock net for the report.  A second clock is kept
	// too, for the register whose own output is the first.
	std::vector<CombNode> via[2] = {std::vector<CombNode>(cg.num_nodes(), Elab::none), std::vector<CombNode>(cg.num_nodes(), Elab::none)};
	std::vector<std::pair<CombNode, CombNode>> work; // (node, clock it carries)
	auto carry = [&](CombNode node, CombNode clock) {
		if (via[0][node] == clock || via[1][node] == clock)
			return;
		int slot = via[0][node] == Elab::none ? 0 : via[1][node] == Elab::none ? 1 : -1;
		if (slot < 0)
			return;
		via[slot][node] = clock;
		work.push_back({node, clock});
	};
	for (CombNode clock : clock_nets)
		carry(clock, clock);
	while (!work.empty()) {
		auto [node, clock] = work.back();
		work.pop_back();
		for (auto &arc : cg.out(node))
			carry(arc.to, clock);
	}
	for (uint32_t r = 0; r < seq->regs().size(); r++) {
		const ModuleSeq::Reg &reg = seq->regs()[r];
		if (reg.d == Elab::none || e.ctx[ci].reg_domain[Elab::CLOCK][r] == kNoDomain)
			continue;
		// A register that divides its own output is not sampling a clock.
		CombNode own_q = CombNode(g.net(reg.q));
		CombNode found = via[0][reg.d] != own_q ? via[0][reg.d] : via[1][reg.d];
		if (found != Elab::none) {
			std::string clock = net_name(g, found);
			e.add_finding("clkdata", "clock_as_data", ci, reg.q,
				      stringf("register samples %s, which is used as a clock in this module", clock), {"clock " + clock});
		}
	}

	// --- data_as_clock ------------------------------------------------------
	for (uint32_t r = 0; r < seq->regs().size(); r++) {
		const ModuleSeq::Reg &reg = seq->regs()[r];
		if (reg.clock == Elab::none)
			continue;
		Elab::GTrace clock = e.gtrace(ci, reg.clock, ModuleSeq::Trace::Clock);
		if (!clock.logic_then_register || clock.has_direct_root || clock.dividers.empty())
			continue;
		std::string from;
		for (uint32_t divider : clock.dividers)
			from += (from.empty() ? "" : ", ") + e.dc.root_names_[divider];
		Elab::ClockUse &use = e.clkdata_generated[from];
		if (use.bits++ == 0) {
			use.instance = ci;
			use.bit = reg.q;
		}
	}
}

void clkdata_finish(Elab &e)
{
	for (auto &it : e.clkdata_generated)
		e.add_finding("clkdata", "data_as_clock", it.second.instance, it.second.bit,
			      stringf("%d flip-flop bit%s are clocked by a signal computed from the register outputs %s: it can glitch; this is "
				      "the first of them",
				      int(it.second.bits), it.second.bits == 1 ? "" : "s", it.first),
			      {"computed from " + it.first});
}

} // namespace checkrtl
YOSYS_NAMESPACE_END
