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
		const Elab::GTrace &clock = e.gtrace(ci, reg.clock, ModuleSeq::Trace::Clock);
		if (!clock.logic_then_register || clock.has_direct_root || clock.dividers.empty())
			continue;
		// One register, gated by enables that latches hold: a divided
		// clock behind clock gates, which does not glitch.
		if (!clock.held.empty() && clock.dividers.size() - clock.held.size() <= 1)
			continue;
		std::string from;
		for (uint32_t divider : clock.dividers)
			if (!std::binary_search(clock.held.begin(), clock.held.end(), divider))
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
			      stringf("%d flip-flop bit%s clocked by a signal computed from the register outputs %s: it can glitch; this is "
				      "the first of them",
				      int(it.second.bits), it.second.bits == 1 ? " is" : "s are", it.first),
			      {"computed from " + it.first});
}

// `clkgate`: a clock gated by a signal that no latch holds.
//
// `gclk = clk & en` is only safe when `en` cannot change while `clk` is high;
// otherwise the gated clock gets a short pulse.  The standard gate holds the
// enable in a latch that is transparent when the clock is low.  The rule walks
// back from each gated clock pin to the signals it is made from:
//
//   * the clock: the one whose root is the domain of the flops;
//   * a latch output, or an enable that goes through a latch inside a child
//     module (a clock-gating cell): held, fine;
//   * a flip-flop output, or anything else: a raw enable.  Reported.
//
// One finding per gated clock net, on the first flop it clocks.
// The cell that drives a net, when exactly one does.
static RTLIL::Cell *driver_cell(const ModuleGraph &g, CombNode net, int *offset = nullptr)
{
	RTLIL::Cell *found = nullptr;
	for (BitId bit : g.net_bits(NetId(net)))
		for (auto &pin : g.drivers(bit)) {
			if (pin.role != PinRole::CellOutput || g.node(pin.node).kind != NodeKind::Cell)
				return nullptr;
			if (found != nullptr && found != g.node(pin.node).cell)
				return nullptr;
			found = g.node(pin.node).cell;
			if (offset != nullptr)
				*offset = pin.offset;
		}
	return found;
}

// `signal` as a function of `clock`: +1 when it is the clock, -1 when it is
// its inverse (`!clk`, `~clk`), 0 when it is neither or cannot be told.
static int phase_of(const ModuleSeq *seq, const RTLIL::SigBit &signal, CombNode clock)
{
	if (signal.wire == nullptr)
		return 0;
	CombNode net = seq->net_of(signal);
	if (net == clock)
		return 1;
	RTLIL::Cell *cell = driver_cell(seq->graph(), net);
	if (cell != nullptr && cell->type.in(ID($not), ID($logic_not)) && cell->getPort(ID::A).size() == 1)
		return -phase_of(seq, cell->getPort(ID::A)[0], clock);
	return 0;
}

// The level of `clock` at which a latch is transparent: +1 high, -1 low, 0
// when it is not a latch of that clock or cannot be told.
static int latch_phase(const ModuleSeq *seq, CombNode latch, CombNode clock)
{
	const ModuleGraph &g = seq->graph();
	const CombGraph &cg = seq->comb();
	if (RTLIL::Process *proc = cg.latch_process(latch)) {
		// `if (cond) q = d;`: one switch, the variable written in one arm.
		if (proc->root_case.switches.size() != 1)
			return 0;
		const RTLIL::SwitchRule *sw = proc->root_case.switches[0];
		if (sw->signal.size() != 1)
			return 0;
		int signal = phase_of(seq, sw->signal[0], clock);
		int written = 0, arms = 0;
		for (auto arm : sw->cases) {
			// An arm that writes the variable back to itself holds it.
			bool writes = !arm->switches.empty();
			for (auto &action : arm->actions)
				for (int k = 0; k < std::min(action.first.size(), action.second.size()); k++)
					if (action.second[k].wire == nullptr || seq->net_of(action.second[k]) != latch)
						writes = true;
			if (!writes)
				continue;
			arms++;
			if (arm->compare.size() == 1 && arm->compare[0].is_fully_const() && arm->compare[0].size() == 1)
				written = arm->compare[0].as_const().as_bool() ? 1 : -1;
			else
				written = 0;
		}
		return arms == 1 ? signal * written : 0;
	}
	RTLIL::Cell *cell = driver_cell(g, latch);
	if (cell != nullptr && cell->type.in(ID($dlatch), ID($adlatch), ID($dlatchsr)) && cell->getPort(ID::EN).size() == 1)
		return phase_of(seq, cell->getPort(ID::EN)[0], clock) * (cell->getParam(ID::EN_POLARITY).as_bool() ? 1 : -1);
	return 0;
}

void clkgate_instance(Elab &e, uint32_t ci)
{
	const ModuleSeq *seq = e.dc.instances_[ci].seq;
	const ModuleGraph &g = seq->graph();
	const CombGraph &cg = seq->comb();

	// The flops of each clock net.
	std::map<CombNode, std::vector<uint32_t>> by_clock;
	for (uint32_t r = 0; r < seq->regs().size(); r++)
		if (seq->regs()[r].clock != Elab::none && e.ctx[ci].reg_domain[Elab::CLOCK][r] != kNoDomain)
			by_clock[seq->regs()[r].clock].push_back(r);

	for (auto &it : by_clock) {
		CombNode pin = it.first;
		DomainId domain = e.ctx[ci].reg_domain[Elab::CLOCK][it.second[0]];
		const std::vector<uint32_t> &domain_roots = e.dc.domains_[Elab::CLOCK][domain].roots;
		// Leaves of the gating logic: where the walk back from the pin stops.
		std::vector<CombNode> roots, flops; // unheld leaves
		bool gated = false;
		std::set<CombNode> seen = {pin};
		std::vector<CombNode> stack = {pin};
		while (!stack.empty() && seen.size() < 4096) {
			CombNode n = stack.back();
			stack.pop_back();
			if (cg.is_net(n)) {
				if (seq->regs_driving(n) != nullptr) {
					flops.push_back(n);
					continue;
				}
				if (cg.is_latch(n))
					continue; // an enable held by a latch
			}
			Range<CombGraph::Arc> preds = cg.in(n);
			if (preds.empty()) {
				if (cg.is_net(n))
					roots.push_back(n);
				continue;
			}
			// The output of a register inside an instance below: all that
			// reaches it is the asynchronous reset of that register.  It
			// is a flop like one of this module, and its reset is not an
			// enable of the clock.
			bool registered = cg.is_net(n);
			for (auto &arc : preds)
				registered = registered && arc.async;
			if (registered) {
				flops.push_back(n);
				continue;
			}
			for (auto &arc : preds) {
				if (arc.async)
					continue;
				if (!arc.copy)
					gated = true;
				if (arc.latched)
					continue; // held by a latch inside a child instance
				if (seen.insert(arc.to).second)
					stack.push_back(arc.to);
			}
		}
		if (!gated)
			continue;
		// Which leaf is the clock?  The one whose root is the flops' domain.
		std::vector<CombNode> enables;
		bool has_clock = false;
		for (CombNode leaf : roots) {
			std::vector<uint32_t> leaf_roots = e.gtrace(ci, leaf, ModuleSeq::Trace::Clock).roots;
			bool is_clock = !leaf_roots.empty() &&
					std::includes(domain_roots.begin(), domain_roots.end(), leaf_roots.begin(), leaf_roots.end());
			if (is_clock)
				has_clock = true;
			else
				enables.push_back(leaf);
		}
		if (!has_clock)
			continue; // made of register outputs only: `clkdata` reports that
		// The plain gate, `clk & en` or `clk | en`: the level of the clock at
		// which the enable must not move is known, and so is what holds it.
		//   and: the enable is held while the clock is high: a latch
		//        transparent when it is low, or a flop of its falling edge;
		//   or:  the other way round.
		std::string clock = net_name(g, pin);
		RTLIL::Cell *gate = driver_cell(g, pin);
		int hold_level = 0; // +1: the enable must be still while the clock is high
		CombNode gate_clock = Elab::none, gate_enable = Elab::none;
		if (gate != nullptr && gate->type.in(ID($and), ID($logic_and), ID($or), ID($logic_or)) && gate->getPort(ID::A).size() == 1 &&
		    gate->getPort(ID::B).size() == 1) {
			CombNode a = seq->net_of(gate->getPort(ID::A)[0]), b = seq->net_of(gate->getPort(ID::B)[0]);
			auto is_clock_leaf = [&](CombNode n) {
				if (n == Elab::none || seq->regs_driving(n) != nullptr || cg.is_latch(n) || !cg.in(n).empty())
					return false;
				std::vector<uint32_t> leaf_roots = e.gtrace(ci, n, ModuleSeq::Trace::Clock).roots;
				return !leaf_roots.empty() && std::includes(domain_roots.begin(), domain_roots.end(), leaf_roots.begin(), leaf_roots.end());
			};
			if (is_clock_leaf(a) != is_clock_leaf(b)) {
				gate_clock = is_clock_leaf(a) ? a : b;
				gate_enable = is_clock_leaf(a) ? b : a;
				hold_level = gate->type.in(ID($and), ID($logic_and)) ? 1 : -1;
			}
		}
		if (hold_level != 0 && gate_enable != Elab::none) {
			if (cg.is_latch(gate_enable)) {
				int phase = latch_phase(seq, gate_enable, gate_clock);
				// Transparent at the level the enable has to be held at.
				if (phase == hold_level)
					e.add_finding("clkgate", "wrong_phase", ci, seq->regs()[it.second[0]].q,
						      stringf("%d flip-flop bit%s clocked by %s, a clock of domain %s gated by the latch %s, which is "
							      "transparent while the clock is %s: the enable can change while the gate lets the clock "
							      "through, and the gated clock gets a short pulse. An %s gate needs a latch that is "
							      "transparent while the clock is %s; this is the first of them",
							      int(it.second.size()), it.second.size() == 1 ? " is" : "s are", clock, e.dc.domain_name(domain),
							      net_name(g, gate_enable), hold_level > 0 ? "high" : "low", hold_level > 0 ? "and" : "or",
							      hold_level > 0 ? "low" : "high"),
						      {"gated clock " + clock, "enable " + net_name(g, gate_enable)});
				else if (phase == 0) {
					// Not a latch of this clock at all?
					bool of_clock = false;
					std::set<CombNode> seen_l = {gate_enable};
					std::vector<CombNode> todo = {gate_enable};
					while (!todo.empty() && seen_l.size() < 256 && !of_clock) {
						CombNode n = todo.back();
						todo.pop_back();
						for (auto &arc : cg.in(n)) {
							if (cg.is_net(arc.to) && seq->regs_driving(arc.to) != nullptr)
								continue;
							if (arc.to == gate_clock)
								of_clock = true;
							else if (seen_l.insert(arc.to).second)
								todo.push_back(arc.to);
						}
					}
					if (!of_clock)
						e.add_finding("clkgate", "latch_clock", ci, seq->regs()[it.second[0]].q,
							      stringf("%d flip-flop bit%s clocked by %s, a clock of domain %s gated by the latch %s, which that "
								      "clock does not control: it holds the enable at times that have nothing to do with the "
								      "gate; this is the first of them",
								      int(it.second.size()), it.second.size() == 1 ? " is" : "s are", clock,
								      e.dc.domain_name(domain), net_name(g, gate_enable)),
							      {"gated clock " + clock, "enable " + net_name(g, gate_enable)});
				}
			} else if (const std::vector<uint32_t> *regs = seq->regs_driving(gate_enable)) {
				// A flop of the same clock net on the edge that starts the
				// level the gate blocks at holds the enable just as well.
				bool held = !regs->empty();
				for (uint32_t r : *regs) {
					const ModuleSeq::Reg &en = seq->regs()[r];
					if (en.clock != gate_clock || en.clock_rising != (hold_level < 0))
						held = false;
				}
				if (held)
					continue;
			}
		}
		enables.insert(enables.end(), flops.begin(), flops.end());
		if (enables.empty())
			continue;
		std::string names;
		for (size_t i = 0; i < enables.size() && i < 3; i++)
			names += (names.empty() ? "" : ", ") + net_name(g, enables[i]);
		if (enables.size() > 3)
			names += stringf(" and %d more", int(enables.size()) - 3);
		e.add_finding("clkgate", "no_latch", ci, seq->regs()[it.second[0]].q,
			      stringf("%d flip-flop bit%s clocked by %s, a clock of domain %s gated by %s with no latch to hold the enable; "
				      "this is the first of them",
				      int(it.second.size()), it.second.size() == 1 ? " is" : "s are", clock, e.dc.domain_name(domain), names),
			      {"gated clock " + clock, "enable " + names});
	}
}

// `looppath`: a clock or an asynchronous reset that goes through a
// combinational loop.
//
// The loop analysis marks the nodes that sit on a loop (CombGraph::loop_of),
// and the tracing notes when the walk from a clock or reset pin crosses one.
// Such a clock oscillates or settles on its own; such a reset can latch
// itself.  One finding per clock or reset net, on the first flop it reaches.
void looppath_instance(Elab &e, uint32_t ci)
{
	const ModuleSeq *seq = e.dc.instances_[ci].seq;
	const ModuleGraph &g = seq->graph();
	std::map<std::pair<bool, CombNode>, std::vector<uint32_t>> flops; // (is reset, net) -> registers
	for (uint32_t r = 0; r < seq->regs().size(); r++) {
		const ModuleSeq::Reg &reg = seq->regs()[r];
		if (reg.clock != Elab::none && e.gtrace(ci, reg.clock, ModuleSeq::Trace::Clock).through_loop)
			flops[{false, reg.clock}].push_back(r);
		for (CombNode control : reg.async)
			if (control != Elab::none && e.gtrace(ci, control, ModuleSeq::Trace::Reset).through_loop)
				flops[{true, control}].push_back(r);
	}
	for (auto &it : flops) {
		bool reset = it.first.first;
		std::string name = net_name(g, it.first.second);
		e.add_finding("looppath", reset ? "reset" : "clock", ci, seq->regs()[it.second[0]].q,
			      stringf("%s %s of %d flip-flop bit%s goes through a combinational loop; this is the first of them",
				      reset ? "asynchronous reset" : "clock", name, int(it.second.size()), it.second.size() == 1 ? "" : "s"),
			      {(reset ? "reset " : "clock ") + name});
	}
}

// `rstclk`: an asynchronous set or reset that is also used as a clock.
//
// A reset is asserted for as long as it takes and released once; a clock
// toggles.  A signal that is both is a design error: every edge of it
// resets some flops while it clocks others, and the flops it clocks sample
// what the flops it resets are in the middle of changing.
//
//   net     the same net is the clock of a flop and the asynchronous set or
//           reset of another, in one module.  One finding per net.
//   domain  a clock of the design and an asynchronous reset of the design
//           have the same root, wherever the flops are (a reset input wired
//           to a clock pin three levels down).  One finding per root.
void rstclk_run(Elab &e)
{
	struct Use {
		size_t bits = 0;
		uint32_t ci = 0;
		BitId bit = 0;
	};
	auto count = [](Use &use, uint32_t ci, BitId bit) {
		if (use.bits++ == 0) {
			use.ci = ci;
			use.bit = bit;
		}
	};
	std::map<uint32_t, Use> clocked, reset; // by root
	std::set<uint32_t> reported;            // roots already reported as a net
	for (uint32_t ci = 0; ci < e.ctx.size(); ci++) {
		if (e.dc.instances_[ci].trusted)
			continue;
		const ModuleSeq *seq = e.dc.instances_[ci].seq;
		const ModuleGraph &g = seq->graph();
		std::map<CombNode, Use> clock_nets, reset_nets;
		for (uint32_t r = 0; r < seq->regs().size(); r++) {
			const ModuleSeq::Reg &reg = seq->regs()[r];
			DomainId cd = e.ctx[ci].reg_domain[Elab::CLOCK][r], rd = e.ctx[ci].reg_domain[Elab::RESET][r];
			if (reg.clock != Elab::none) {
				count(clock_nets[reg.clock], ci, reg.q);
				if (cd != kNoDomain)
					for (uint32_t root : e.dc.domains_[Elab::CLOCK][cd].roots)
						count(clocked[root], ci, reg.q);
			}
			for (CombNode control : reg.async)
				if (control != Elab::none)
					count(reset_nets[control], ci, reg.q);
			if (rd != kNoDomain)
				for (uint32_t root : e.dc.domains_[Elab::RESET][rd].roots)
					count(reset[root], ci, reg.q);
		}
		for (auto &it : reset_nets) {
			auto clock = clock_nets.find(it.first);
			if (clock == clock_nets.end())
				continue;
			std::string name = net_name(g, it.first);
			for (uint32_t root : e.gtrace(ci, it.first, ModuleSeq::Trace::Reset).roots)
				reported.insert(root);
			e.add_finding("rstclk", "net", ci, it.second.bit,
				      stringf("%s is the asynchronous set or reset of %d flip-flop bit%s and the clock of %d (the first is %s); "
					      "this is the first flop it resets",
					      name, int(it.second.bits), it.second.bits == 1 ? "" : "s", int(clock->second.bits),
					      net_name(g, CombNode(g.net(clock->second.bit)))),
				      {"reset and clock " + name});
		}
	}
	for (auto &it : reset) {
		auto clock = clocked.find(it.first);
		if (clock == clocked.end() || reported.count(it.first))
			continue;
		const std::string &name = e.dc.root_names_[it.first];
		const ModuleGraph &cg = e.dc.instances_[clock->second.ci].seq->graph();
		e.add_finding("rstclk", "domain", it.second.ci, it.second.bit,
			      stringf("%s is an asynchronous set or reset of %d flip-flop bit%s and a clock of %d (the first is %s); "
				      "this is the first flop it resets",
				      name, int(it.second.bits), it.second.bits == 1 ? "" : "s", int(clock->second.bits),
				      e.qualified(clock->second.ci, net_name(cg, CombNode(cg.net(clock->second.bit))))),
			      {"reset and clock " + name});
	}
}

} // namespace checkrtl
YOSYS_NAMESPACE_END
