// checkrtl rules `dftclk` and `dftrst`: clocks and asynchronous resets that a
// tester does not control.
//
// For scan test every flip-flop has to be clocked from a pin of the design,
// and its asynchronous set / reset held off from one, while the chains shift
// (Williams and Parker, "Design for testability: a survey", 1982; Abramovici,
// Breuer and Friedman, "Digital Systems Testing and Testable Design", 1990;
// Bushnell and Agrawal, "Essentials of Electronic Testing", 2000).  A clock
// or a reset is traced back to where it starts, the way the clock and reset
// domains are found, and reported when that is not one input of the design:
//
//  * `generated`: it is made by a register (a divided clock, a reset that is
//    the output of a flip-flop, a reset synchronizer).
//  * `gated`: it also depends on other signals (an enable ANDed into the
//    clock, a soft reset ORed into the reset), from inputs or registers.
//  * `constant` (clocks): the clock is tied off, or test mode switches it off.
//  * `internal`: it starts somewhere that is not an input of the design: the
//    output of a cell the design has no description of, a net with no driver.
//
// Designs deal with these by a test mode: a multiplexer that puts the test
// clock in place of the divided one, a scan enable ORed into the clock gate,
// a test reset.  -testmode <port>[=0|1] gives the value of such a pin during
// test.  It is propagated as a constant before anything is traced, so a
// bypass that works makes the finding go away, and what is left is what test
// mode does not cover.
//
// No rule of this file runs unless it is named with -rule or -testmode is
// given.
// One finding per cause (the registers or the signals the clock comes from),
// on the first flip-flop, with the number of flip-flop bits behind it.

#include <cmath>

#include "../check.h"
#include "../clock_elab.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

void dft_run(DesignCdc::Elab &e)
{
	using Elab = DesignCdc::Elab;
	struct Cause {
		uint32_t instance;
		BitId bit;
		size_t bits = 0;
		std::string kind, names;
	};
	// By rule: clock, reset.  Keyed by kind and names.
	std::map<std::string, Cause> causes[2];
	static const char *const rules[2] = {"dftclk", "dftrst"};

	auto is_design_input = [&](uint32_t root) {
		auto &site = e.dc.root_sites_[root];
		if (e.dc.instances_[site.first].parent >= 0)
			return false;
		RTLIL::SigBit bit = e.dc.instances_[site.first].seq->graph().sigbit(site.second);
		return bit.wire != nullptr && bit.wire->port_input;
	};
	auto join = [&](std::vector<uint32_t> ids) {
		std::set<std::string> names;
		for (uint32_t id : ids)
			names.insert(e.dc.root_names_[id]);
		std::string text;
		int listed = 0;
		for (auto &name : names) {
			if (listed == 4) {
				text += stringf(" and %d more", int(names.size()) - listed);
				break;
			}
			text += (text.empty() ? "" : ", ") + name;
			listed++;
		}
		return text;
	};

	// "made by the register div", "that depends on several signals (a, b)"
	auto how_text = [&](const std::string &id, const Cause &c) {
		bool by_register = id.size() > 4 && id.compare(id.size() - 4, 4, ":reg") == 0;
		if (c.kind == "generated")
			return stringf("made by the register%s %s", c.names.find(',') == std::string::npos ? "" : "s", c.names);
		if (c.kind == "constant")
			return std::string(e.dc.testmode ? "that is constant: tied off, or switched off by test mode" : "that is constant: tied off");
		if (c.kind == "internal")
			return stringf("that starts at %s, which is not an input of the design", c.names);
		if (by_register)
			return stringf("that also depends on the register%s %s", c.names.find(',') == std::string::npos ? "" : "s", c.names);
		return stringf("that depends on several signals (%s)", c.names);
	};

	for (uint32_t ci = 0; ci < e.ctx.size(); ci++) {
		const ModuleSeq *seq = e.dc.instances_[ci].seq;
		// (net, which) -> key into causes, empty when the net is fine.
		std::map<std::pair<CombNode, int>, std::string> memo;
		auto classify = [&](CombNode net, int which, BitId q) -> std::string {
			auto key = std::make_pair(net, which);
			auto it = memo.find(key);
			if (it != memo.end())
				return it->second;
			const Elab::GTrace &trace = e.gtrace(ci, net, which == 0 ? ModuleSeq::Trace::Clock : ModuleSeq::Trace::Reset);
			Cause cause{ci, q, 0, "", ""};
			std::vector<uint32_t> outside;
			for (uint32_t root : trace.roots)
				if (!is_design_input(root) && std::find(trace.dividers.begin(), trace.dividers.end(), root) == trace.dividers.end())
					outside.push_back(root);
			// A reset is traced through the registers that make it, to
			// the reset of those: look for them here.
			std::set<std::string> made_by;
			if (which == 1) {
				const CombGraph &cg = seq->comb();
				std::set<CombNode> seen = {net};
				std::vector<CombNode> stack = {net};
				while (!stack.empty() && seen.size() < 1024) {
					CombNode n = stack.back();
					stack.pop_back();
					if (cg.is_net(n) && seq->regs_driving(n) != nullptr) {
						BitId bit = seq->regs()[(*seq->regs_driving(n))[0]].q;
						made_by.insert(e.dc.root_names_[e.named_root(ci, bit)]);
						continue;
					}
					for (auto &arc : cg.in(n))
						if (!arc.async && seen.insert(arc.to).second)
							stack.push_back(arc.to);
				}
			}
			if (!made_by.empty()) {
				cause.kind = "generated";
				for (auto &name : made_by)
					cause.names += (cause.names.empty() ? "" : ", ") + name;
			} else if (which == 0 && trace.roots.empty() && trace.dividers.empty()) {
				cause.kind = "constant";
				cause.names = e.dc.root_names_[e.named_root(ci, q)];
			} else if (!trace.dividers.empty()) {
				cause.kind = trace.has_direct_root ? "gated" : "generated";
				cause.names = join(trace.dividers);
			} else if (!outside.empty()) {
				cause.kind = "internal";
				cause.names = join(outside);
			} else if (trace.roots.size() > 1) {
				cause.kind = "gated";
				cause.names = join(trace.roots);
			}
			std::string id;
			if (!cause.kind.empty()) {
				id = cause.kind + ":" + cause.names;
				if (cause.kind == "gated" && !trace.dividers.empty())
					id += ":reg";
				causes[which].emplace(id, cause);
			}
			return memo[key] = id;
		};
		bool score = e.wants("dftscore"), scan = e.wants("dftscan");
		for (uint32_t r = 0; r < seq->regs().size(); r++) {
			auto &reg = seq->regs()[r];
			std::string clock_id;
			std::set<std::string> reset_ids;
			if (reg.clock != Elab::none && (score || scan || e.wants("dftclk"))) {
				clock_id = classify(reg.clock, 0, reg.q);
				if (!clock_id.empty()) {
					causes[0][clock_id].bits++;
					e.dc.dft_offenders[0][seq].insert(r);
				}
			}
			if (score || scan || e.wants("dftrst"))
				for (CombNode control : reg.async)
					if (control != Elab::none) {
						std::string id = classify(control, 1, reg.q);
						if (!id.empty()) {
							causes[1][id].bits++;
							e.dc.dft_offenders[1][seq].insert(r);
							reset_ids.insert(id);
						}
					}
			// `dftscan`: the register itself, with why.
			if (!scan || (clock_id.empty() && reset_ids.empty()))
				continue;
			std::string why;
			std::vector<std::string> pins;
			if (!clock_id.empty()) {
				const Cause &c = causes[0][clock_id];
				why = "it is clocked by a clock " + how_text(clock_id, c);
				pins.push_back("clock from " + c.names);
			}
			for (auto &id : reset_ids) {
				const Cause &c = causes[1][id];
				why += std::string(why.empty() ? "it is" : "; it is also") + " asynchronously reset by a signal " + how_text(id, c);
				pins.push_back("reset from " + c.names);
			}
			e.add_finding("dftscan", clock_id.empty() ? "reset" : reset_ids.empty() ? "clock" : "clock_and_reset", ci, reg.q,
				      "register cannot go in a scan chain as it is: " + why, pins);
		}
	}

	for (int which = 0; which < 2; which++)
		for (auto &it : causes[which]) {
			if (!e.wants(rules[which]))
				continue;
			const Cause &c = it.second;
			const char *what = which == 0 ? "clocked by a clock" : "asynchronously reset by a signal";
			std::string how = how_text(it.first, c);
			std::string fix = which == 0 ? "a tester cannot clock them from a pin, so they cannot go in a scan chain"
						     : "a tester cannot hold it off from a pin, so it can reset them while a scan chain shifts";
			e.add_finding(rules[which], c.kind, c.instance, c.bit,
				      stringf("%d flip-flop bit%s %s %s: %s; this is the first of them. Give it a bypass in test mode, and name the "
					      "test mode pin with -testmode",
					      int(c.bits), c.bits == 1 ? " is" : "s are", what, how, fix),
				      {(which == 0 ? "clock from " : "reset from ") + c.names});
		}
}

// `dftx`: an unknown value that a flip-flop captures.
//
// A scan flip-flop that captures an `x` during test spoils the signature of a
// compactor and masks the faults seen with it (Bushnell and Agrawal, 2000;
// Wang, Wu and Wen, "VLSI Test Principles and Architectures", 2006).  The
// places a value is unknown to the pattern generator:
//
//  * `memory`: what a memory reads; its content is not set by scan.
//  * `blackbox`: an output of a cell the design only has a declaration of
//    (an analog block, a hard macro).
//  * `undriven`: a net with no driver.
//  * `assigned_x`: an `x` written in the RTL (rule `xsource`).
//
// From each, forward through the combinational logic of the module to the
// flip-flops that capture it.  The usual cure is a bypass in test mode (a
// multiplexer that takes the write data, or a constant, in place of the read
// data): with -testmode the path through the functional side is cut by the
// constant, and the finding goes away.  One finding per source (a memory, a
// cell, a wire) and per module, with the number of flip-flop bits it reaches
// there; what leaves a module unknown is followed in the modules above.  The
// register a synchronous memory reads into counts as the memory.
namespace {

struct DftX {
	DesignCdc::Elab &e;
	// What leaves a module unknown: output port bit -> (kind, source name).
	using Outputs = std::map<BitId, std::pair<std::string, std::string>>;
	std::map<const ModuleSeq *, Outputs> memo;
	std::map<const ModuleSeq *, uint32_t> first_instance;

	explicit DftX(DesignCdc::Elab &e) : e(e) {}

	// `$0\pick`, `$1\pick[0:0]`: the variable a process temporary stands for.
	static std::string source_name(const ModuleGraph &g, NetId net, RTLIL::Wire *wire)
	{
		for (BitId bit : g.net_bits(net))
			if (g.sigbit(bit).wire->name.isPublic())
				return g.sigbit(bit).wire->name.unescape();
		std::string name = wire->name.unescape();
		size_t slash = name.find('\\');
		if (name[0] == '$' && slash != std::string::npos && name.find_first_not_of("0123456789", 1) == slash) {
			name = name.substr(slash + 1);
			size_t bracket = name.rfind('[');
			if (bracket != std::string::npos && name.find(':', bracket) != std::string::npos)
				name = name.substr(0, bracket);
		}
		return name;
	}

	const Outputs &analyse(const ModuleSeq *seq)
	{
		auto found = memo.find(seq);
		if (found != memo.end())
			return found->second;
		const ModuleGraph &g = seq->graph();
		const CombGraph &cg = seq->comb();
		RTLIL::Module *module = g.module();

		struct Source {
			std::string kind, name;
			std::vector<CombNode> nets;
		};
		std::map<std::string, Source> sources;
		auto add = [&](const std::string &kind, const std::string &name, const RTLIL::SigSpec &sig) {
			Source &src = sources[kind + ":" + name];
			src.kind = kind;
			src.name = name;
			for (auto bit : sig)
				if (bit.wire != nullptr)
					src.nets.push_back(seq->net_of(bit));
		};
		for (auto cell : module->cells()) {
			if (cell->type.in(ID($memrd), ID($memrd_v2))) {
				add("memory", "memory " + RTLIL::unescape_id(cell->getParam(ID::MEMID).decode_string()), cell->getPort(ID::DATA));
			} else if (cell->type.in(ID($mem), ID($mem_v2))) {
				add("memory", "memory " + RTLIL::unescape_id(cell->getParam(ID::MEMID).decode_string()), cell->getPort(ID::RD_DATA));
			} else {
				RTLIL::Module *child = module->design->module(cell->type);
				if (child == nullptr || !child->get_blackbox_attribute())
					continue;
				for (auto &conn : cell->connections())
					if (cell->output(conn.first))
						add("blackbox", "cell " + cell->name.unescape() + " (" + readable_module_name(child) + ")", conn.second);
			}
		}
		// What the instances below let out.
		for (auto &inst : seq->insts()) {
			if (inst.child == nullptr)
				continue;
			const Outputs outputs = analyse(inst.child); // a copy: the memo may grow
			const ModuleGraph &cgph = inst.child->graph();
			for (auto &out : outputs) {
				RTLIL::SigBit port_bit = cgph.sigbit(out.first);
				if (!inst.cell->hasPort(port_bit.wire->name))
					continue;
				RTLIL::SigSpec actual = inst.cell->getPort(port_bit.wire->name);
				if (port_bit.offset >= actual.size())
					continue;
				std::string name = out.second.second;
				// `memory mem` -> `memory u_ram.mem`
				size_t space = name.find(' ');
				std::string prefix = inst.cell->name.unescape() + ".";
				name = out.second.first == "memory" || out.second.first == "blackbox" ? name.substr(0, space + 1) + prefix + name.substr(space + 1)
												      : prefix + name;
				add(out.second.first, name, RTLIL::SigSpec(actual[port_bit.offset]));
			}
		}
		for (auto wire : g.wires()) {
			if (wire->name.unescape().find("$memwr$") != std::string::npos)
				continue; // the defaults of a memory write port
			BitId base = g.wire_base(wire);
			for (int i = 0; i < wire->width; i++) {
				NetId net = g.net(base + i);
				if (cg.x_source(CombNode(net)) != 0) {
					add("assigned_x", source_name(g, net, wire), RTLIL::SigBit(wire, i));
					continue;
				}
				if (!wire->name.isPublic())
					continue;
				bool driven = false;
				for (BitId bit : g.net_bits(net))
					driven = driven || g.is_driven(bit) || g.has_init(bit) || g.sigbit(bit).wire->port_input;
				if (!driven && !cg.is_const(CombNode(net)))
					add("undriven", wire->name.unescape(), RTLIL::SigBit(wire, i));
			}
		}

		Outputs outputs;
		uint32_t ci = first_instance[seq];
		for (auto &it : sources) {
			Source &src = it.second;
			// The register a synchronous memory reads into is part of the
			// memory: what it holds is as unknown as what it read.
			if (src.kind == "memory") {
				std::set<CombNode> seen(src.nets.begin(), src.nets.end());
				std::vector<CombNode> stack = src.nets;
				while (!stack.empty() && seen.size() < 20000) {
					CombNode n = stack.back();
					stack.pop_back();
					if (cg.is_net(n))
						if (auto captured = seq->regs_capturing(n))
							for (uint32_t r : *captured)
								src.nets.push_back(seq->net_of(g.sigbit(seq->regs()[r].q)));
					for (auto &arc : cg.out(n))
						if (arc.copy && !arc.async && seen.insert(arc.to).second)
							stack.push_back(arc.to);
				}
			}
			std::set<CombNode> seen(src.nets.begin(), src.nets.end());
			std::vector<CombNode> stack = src.nets;
			std::set<uint32_t> regs;
			while (!stack.empty() && seen.size() < 20000) {
				CombNode n = stack.back();
				stack.pop_back();
				if (cg.is_net(n)) {
					if (auto captured = seq->regs_capturing(n))
						for (uint32_t r : *captured)
							if (!seen.count(seq->net_of(g.sigbit(seq->regs()[r].q))))
								regs.insert(r);
					for (BitId bit : g.net_bits(NetId(n))) {
						RTLIL::SigBit sig = g.sigbit(bit);
						if (sig.wire->port_output)
							outputs.emplace(bit, std::make_pair(src.kind, src.name));
					}
				}
				for (auto &arc : cg.out(n))
					if (!arc.async && seen.insert(arc.to).second)
						stack.push_back(arc.to);
			}
			if (regs.empty())
				continue;
			e.dc.dft_offenders[2][seq].insert(regs.begin(), regs.end());
			const char *why = src.kind == "memory"	   ? "its content is not set by scan"
					  : src.kind == "blackbox" ? "the design has no description of it"
					  : src.kind == "undriven" ? "it has no driver"
								   : "the RTL assigns it x";
			e.add_finding("dftx", src.kind, ci, seq->regs()[*regs.begin()].q,
				      stringf("%d flip-flop bit%s capture%s a value that depends on %s%s, which is unknown during test (%s): an unknown "
					      "captured in a scan chain masks faults and spoils a compacted response; this is the first of them. "
					      "Bypass it in test mode, and name the test mode pin with -testmode",
					      int(regs.size()), regs.size() == 1 ? "" : "s", regs.size() == 1 ? "s" : "",
					      src.kind == "undriven" || src.kind == "assigned_x" ? "signal " : "", src.name, why),
				      {"unknown from " + src.name});
		}
		return memo[seq] = outputs;
	}
};

} // namespace

void dftx_run(DesignCdc::Elab &e)
{
	DftX x(e);
	for (uint32_t ci = 0; ci < e.ctx.size(); ci++)
		x.first_instance.emplace(e.dc.instances_[ci].seq, ci);
	for (uint32_t ci = 0; ci < e.ctx.size(); ci++)
		x.analyse(e.dc.instances_[ci].seq);
}

// `dftlatch`, `dfttri`, `dftpulse`: the other structures scan design rules
// ask about (Williams and Parker, 1982; Abramovici, Breuer and Friedman, 1990).
//
//  * `dftlatch`: a latch that holds data.  It is not a scan cell: what it
//    holds at capture is whatever went through it last, unless test mode
//    makes it transparent.  The latch of a clock gate (its value reaches a
//    clock) is left out: `clkgate` and `dftclk` look at those.
//  * `dfttri`: a tri-state driver whose enable depends on registers.  While a
//    chain shifts the registers take arbitrary values: two drivers of a bus
//    can be on at once, and a pad can turn round against the tester.
//  * `dftpulse`: a clock or an asynchronous set / reset in whose logic one
//    signal arrives by more than one path (`a & ~a_delayed`): a pulse
//    generator, or a glitch when the paths have different delays.  A tester
//    cannot time it.
//
// With -testmode the constant of test mode is applied first, so an enable
// forced off, a latch forced open or a path cut by a bypass does not count.
// What is behind a pin of a module, back to its registers and its inputs.
static void dft_cone(const ModuleSeq *seq, CombNode pin, std::set<CombNode> &cone, std::set<CombNode> &registers)
{
	const CombGraph &cg = seq->comb();
	std::vector<CombNode> stack = {pin};
	cone.insert(pin);
	while (!stack.empty() && cone.size() < 4096) {
		CombNode n = stack.back();
		stack.pop_back();
		if (cg.is_net(n) && seq->regs_driving(n) != nullptr) {
			registers.insert(n);
			continue;
		}
		// What a latch holds is not a second path of its enable: the
		// latch of a clock gate is clocked by the clock it gates.
		if (cg.is_net(n) && n != pin && cg.is_latch(n))
			continue;
		for (auto &arc : cg.in(n))
			if (!arc.async && !arc.latched && cone.insert(arc.to).second)
				stack.push_back(arc.to);
	}
}

void dft_structures_run(DesignCdc::Elab &e)
{
	// The nets that make clocks, per module: what is behind the clock of a
	// register, and, in the modules below, what is behind an output that
	// such a net is connected to (the latch of a clock gate cell).
	std::map<const ModuleSeq *, std::set<CombNode>> clock_nets;
	{
		std::set<const ModuleSeq *> seqs;
		for (uint32_t ci = 0; ci < e.ctx.size(); ci++)
			seqs.insert(e.dc.instances_[ci].seq);
		for (auto seq : seqs) {
			std::set<CombNode> registers, pins;
			for (auto &reg : seq->regs())
				if (reg.clock != DesignCdc::Elab::none && pins.insert(reg.clock).second)
					dft_cone(seq, reg.clock, clock_nets[seq], registers);
		}
		for (int round = 0, changed = 1; changed && round < 16; round++) {
			changed = 0;
			for (auto seq : seqs) {
				std::set<CombNode> &mine = clock_nets[seq];
				for (auto &inst : seq->insts()) {
					if (inst.child == nullptr)
						continue;
					const ModuleGraph &cg = inst.child->graph();
					std::set<CombNode> &theirs = clock_nets[inst.child];
					// Up: the clock of a register below comes in by an
					// input of its module, so what is connected to that
					// input here makes a clock too (a core whose clock
					// gate and whose registers are in sibling modules).
					if (!theirs.empty())
						for (auto wire : cg.wires()) {
							if (!wire->port_input || !inst.cell->hasPort(wire->name))
								continue;
							RTLIL::SigSpec actual = inst.cell->getPort(wire->name);
							for (int i = 0; i < wire->width && i < actual.size(); i++) {
								if (actual[i].wire == nullptr || !theirs.count(CombNode(cg.net(cg.wire_base(wire) + i))))
									continue;
								CombNode net = seq->net_of(actual[i]);
								if (mine.count(net))
									continue;
								std::set<CombNode> registers;
								dft_cone(seq, net, mine, registers);
								changed = 1;
							}
						}
					if (mine.empty())
						continue;
					for (auto wire : cg.wires()) {
						if (!wire->port_output || !inst.cell->hasPort(wire->name))
							continue;
						RTLIL::SigSpec actual = inst.cell->getPort(wire->name);
						for (int i = 0; i < wire->width && i < actual.size(); i++) {
							if (actual[i].wire == nullptr || !mine.count(seq->net_of(actual[i])))
								continue;
							CombNode port = CombNode(cg.net(cg.wire_base(wire) + i));
							if (theirs.count(port))
								continue;
							std::set<CombNode> registers;
							dft_cone(inst.child, port, theirs, registers);
							// through the latch too: it is part of the gate
							for (bool more = true; more;) {
								more = false;
								for (CombNode n : std::set<CombNode>(theirs))
									if (inst.child->comb().is_net(n) && inst.child->comb().is_latch(n))
										for (auto &arc : inst.child->comb().in(n))
											if (!arc.async && theirs.insert(arc.to).second)
												more = true;
							}
							changed = 1;
						}
					}
				}
			}
		}
	}

	using Elab = DesignCdc::Elab;
	std::set<const ModuleSeq *> done;
	for (uint32_t ci = 0; ci < e.ctx.size(); ci++) {
		const ModuleSeq *seq = e.dc.instances_[ci].seq;
		if (!done.insert(seq).second)
			continue;
		const ModuleGraph &g = seq->graph();
		const CombGraph &cg = seq->comb();
		RTLIL::Module *module = g.module();

		// What is behind a pin, back to the registers and the inputs.
		auto cone_of = [&](CombNode pin, std::set<CombNode> &cone, std::set<CombNode> &registers) { dft_cone(seq, pin, cone, registers); };
		auto net_name = [&](CombNode n) {
			RTLIL::SigBit best = g.sigbit(g.net_bits(NetId(n))[0]);
			for (BitId bit : g.net_bits(NetId(n)))
				if (g.sigbit(bit).wire->name.isPublic()) {
					best = g.sigbit(bit);
					break;
				}
			return Elab::bit_name(best);
		};

		// --- dftpulse, and the nets that make clocks (for dftlatch)
		const std::set<CombNode> &clock_logic = clock_nets[seq];
		std::map<std::pair<CombNode, int>, std::vector<uint32_t>> pins; // (net, clock / reset) -> registers
		for (uint32_t r = 0; r < seq->regs().size(); r++) {
			auto &reg = seq->regs()[r];
			if (reg.clock != Elab::none)
				pins[{reg.clock, 0}].push_back(r);
			for (CombNode control : reg.async)
				if (control != Elab::none)
					pins[{control, 1}].push_back(r);
		}
		for (auto &it : pins) {
			std::set<CombNode> cone, registers;
			cone_of(it.first.first, cone, registers);
			if (!e.wants("dftpulse") || cone.size() < 3)
				continue;
			// A net that feeds the cone twice reaches the pin by two paths.
			std::set<std::string> twice;
			for (CombNode n : cone) {
				if (!cg.is_net(n) || n == it.first.first || cg.is_const(n))
					continue;
				std::set<CombNode> into;
				for (auto &arc : cg.out(n))
					if (!arc.async && !arc.copy && cone.count(arc.to))
						into.insert(arc.to);
				if (into.size() >= 2)
					twice.insert(net_name(n));
			}
			if (twice.empty())
				continue;
			std::string names;
			int listed = 0;
			for (auto &name : twice) {
				if (listed++ == 3) {
					names += stringf(" and %d more", int(twice.size()) - 3);
					break;
				}
				names += (names.empty() ? "" : ", ") + name;
			}
			e.add_finding("dftpulse", it.first.second == 0 ? "clock" : "reset", ci, seq->regs()[it.second[0]].q,
				      stringf("%d flip-flop bit%s %s %s, in whose logic %s arrive%s by more than one path: a pulse generator, or a "
					      "glitch when the paths differ in delay, that a tester cannot time; this is the first of them. Take the "
					      "signal from a pin in test mode",
					      int(it.second.size()), it.second.size() == 1 ? " is" : "s are",
					      it.first.second == 0 ? "clocked by" : "asynchronously reset by", net_name(it.first.first), names,
					      twice.size() == 1 ? "s" : ""),
				      {"reconvergent " + names});
		}

		// --- dftlatch
		if (e.wants("dftlatch")) {
			auto report = [&](RTLIL::Wire *wire, int bits, BitId first) {
				e.add_finding("dftlatch", "data", ci, first,
					      stringf("latch (%d bit%s) that holds data: it is not a scan cell, and what it holds at capture is unknown "
						      "unless test mode makes it transparent",
						      bits, bits == 1 ? "" : "s"),
					      {"latch " + wire->name.unescape()});
			};
			std::set<CombNode> cell_latches;
			for (auto cell : module->cells())
				if (cell->type.in(ID($dlatch), ID($adlatch), ID($dlatchsr)))
					for (auto bit : cell->getPort(ID::Q))
						if (bit.wire != nullptr)
							cell_latches.insert(seq->net_of(bit));
			for (auto wire : g.wires()) {
				if (!wire->name.isPublic() || wire->name.unescape().find("$func$") != std::string::npos)
					continue;
				BitId base = g.wire_base(wire);
				int bits = 0;
				for (int i = 0; i < wire->width; i++) {
					CombNode net = CombNode(g.net(base + i));
					if ((cg.is_latch(net) || cell_latches.count(net)) && !clock_logic.count(net))
						bits++;
				}
				if (bits > 0)
					report(wire, bits, base);
			}
		}

		// --- dfttri
		if (e.wants("dfttri"))
			for (auto cell : module->cells()) {
				RTLIL::SigBit enable;
				if (cell->type.in(ID($tribuf), ID($_TBUF_))) {
					enable = cell->getPort(cell->type == ID($tribuf) ? ID::EN : ID::E)[0];
				} else if (cell->type == ID($mux)) {
					auto all_z = [](const RTLIL::SigSpec &sig) {
						for (auto bit : sig)
							if (bit.wire != nullptr || bit.data != RTLIL::State::Sz)
								return false;
						return sig.size() > 0;
					};
					if (!all_z(cell->getPort(ID::A)) && !all_z(cell->getPort(ID::B)))
						continue;
					enable = cell->getPort(ID::S)[0];
				} else
					continue;
				if (enable.wire == nullptr)
					continue;
				std::set<CombNode> cone, registers;
				cone_of(seq->net_of(enable), cone, registers);
				if (registers.empty())
					continue;
				RTLIL::SigBit out;
				for (auto bit : cell->getPort(ID::Y))
					if (bit.wire != nullptr) {
						out = bit;
						break;
					}
				if (out.wire == nullptr)
					continue;
				// The name the designer gave the net (the pad), not the
				// frontend's name for the output of the multiplexer.
				for (BitId bit : g.net_bits(g.net(g.bit_id(out))))
					if (g.sigbit(bit).wire->name.isPublic()) {
						out = g.sigbit(bit);
						break;
					}
				std::string names;
				int listed = 0;
				for (CombNode n : registers) {
					if (listed++ == 3) {
						names += stringf(" and %d more", int(registers.size()) - 3);
						break;
					}
					names += (names.empty() ? "" : ", ") + net_name(n);
				}
				e.add_finding("dfttri", "enable_from_register", ci, g.bit_id(out),
					      stringf("tri-state driver (%d bit%s) whose enable depends on the register%s %s: while a scan chain shifts "
						      "they take arbitrary values, so drivers of one bus can be on together and a pad can turn round. "
						      "Force the enable in test mode",
						      cell->getPort(ID::Y).size(), cell->getPort(ID::Y).size() == 1 ? "" : "s",
						      registers.size() == 1 ? "" : "s", names),
					      {"enable from " + names});
			}
	}
}

// `dftscore`: how ready for test the design is, and where it is worst.
//
// Per module, three figures between 0 and 1:
//
//  * scan: the share of its flip-flop bits that no scan rule (`dftclk`,
//    `dftrst`, `dftx`) objects to;
//  * controllability and observability: the entropy measure of rule
//    `testability`, averaged over the signals of the module.
//
// The score of a module is 100 * (scan / 2 + controllability / 4 +
// observability / 4): half for what stops scan from working at all, half for
// how hard the logic is to test once it does.  The score of the design is
// the same formula on the figures of all its modules, each instance counted,
// weighted by flip-flop bits for scan and by signal bits for the other two.
// The rule reports it on the top module (kind `design`) and then the
// -dftscore-modules lowest modules (kind `module`), worst first, with what
// costs them their points: the place to start.
void dftscore_run(DesignCdc::Elab &e)
{
	struct Row {
		const ModuleSeq *seq;
		uint32_t ci;
		size_t instances = 0, flops = 0, off[3] = {0, 0, 0}, off_any = 0;
		ModuleTestability t;
		double scan = 1.0, score = 100.0;
		std::string name;
	};
	std::map<const ModuleSeq *, size_t> index;
	std::vector<Row> rows;
	int top = -1;
	for (uint32_t ci = 0; ci < e.ctx.size(); ci++) {
		const ModuleSeq *seq = e.dc.instances_[ci].seq;
		if (top < 0 && e.dc.instances_[ci].parent < 0)
			top = int(ci);
		auto it = index.find(seq);
		if (it == index.end()) {
			it = index.emplace(seq, rows.size()).first;
			Row row;
			row.seq = seq;
			row.ci = ci;
			row.name = readable_module_name(seq->graph().module());
			// (read_verilog keeps the address and data of a memory write
			// in wires that look like registers: not flip-flops)
			for (auto &reg : seq->regs())
				if (seq->graph().sigbit(reg.q).wire->name.unescape().find("$memwr$") == std::string::npos)
					row.flops++;
			std::set<uint32_t> any;
			for (int k = 0; k < 3; k++) {
				auto found = e.dc.dft_offenders[k].find(seq);
				if (found == e.dc.dft_offenders[k].end())
					continue;
				row.off[k] = found->second.size();
				any.insert(found->second.begin(), found->second.end());
			}
			row.off_any = any.size();
			row.off_any = std::min(row.off_any, row.flops);
			if (row.flops > 0)
				row.scan = 1.0 - double(row.off_any) / double(row.flops);
			rows.push_back(row);
		}
		rows[it->second].instances++;
	}
	// The measure of each module is its own: the modules in parallel.
	parallel_for(rows.size(), [&](size_t i) {
		Row &row = rows[i];
		row.t = module_testability(row.seq->graph());
		row.score = 100.0 * (0.5 * row.scan + 0.25 * row.t.controllability + 0.25 * row.t.observability);
	});
	if (rows.empty() || top < 0)
		return;
	// A signal of the module to hang the finding on.
	auto anchor = [&](const Row &row, BitId &bit) {
		const ModuleGraph &g = row.seq->graph();
		for (auto &reg : row.seq->regs())
			if (g.sigbit(reg.q).wire->name.isPublic()) {
				bit = reg.q;
				return true;
			}
		for (auto wire : g.wires())
			if (wire->name.isPublic()) {
				bit = g.wire_base(wire);
				return true;
			}
		return false;
	};

	double flops = 0, off = 0, bits = 0, control = 0, observe = 0;
	for (auto &row : rows) {
		double n = double(row.instances);
		flops += n * double(row.flops);
		off += n * double(row.off_any);
		bits += n * double(row.t.bits);
		control += n * double(row.t.bits) * row.t.controllability;
		observe += n * double(row.t.bits) * row.t.observability;
	}
	double scan = flops > 0 ? 1.0 - off / flops : 1.0;
	double c = bits > 0 ? control / bits : 1.0, o = bits > 0 ? observe / bits : 1.0;
	double design = 100.0 * (0.5 * scan + 0.25 * c + 0.25 * o);

	std::vector<const Row *> worst;
	for (auto &row : rows)
		if (row.flops > 0 || row.t.bits > 0)
			worst.push_back(&row);
	std::sort(worst.begin(), worst.end(), [](const Row *a, const Row *b) {
		long sa = std::lround(a->score * 10), sb = std::lround(b->score * 10);
		if (sa != sb)
			return sa < sb;
		if (a->off_any != b->off_any)
			return a->off_any > b->off_any;
		return a->name < b->name;
	});
	int listed = std::min<int>(std::max(0, e.dc.dftscore_modules), int(worst.size()));

	BitId bit;
	for (auto &row : rows)
		if (row.ci == uint32_t(top) && anchor(row, bit))
			e.add_finding("dftscore", "design", row.ci, bit,
				      stringf("DFT score of the design: %.0f/100. Scan %.2f (%.0f of %.0f flip-flop bits have a clock and a reset a "
					      "tester controls and capture no unknown value), average controllability %.2f, average observability "
					      "%.2f, over %d module%s; the %d lowest are listed as kind module",
					      design, scan, flops - off, flops, c, o, int(worst.size()), worst.size() == 1 ? "" : "s", listed),
				      {stringf("score %.0f", design)});
	for (int k = 0; k < listed; k++) {
		const Row &row = *worst[k];
		if (!anchor(row, bit))
			continue;
		std::string why;
		if (row.off_any > 0)
			why = stringf("%d of %d flip-flop bits are off scan (dftclk %d, dftrst %d, dftx %d)", int(row.off_any), int(row.flops),
				      int(row.off[0]), int(row.off[1]), int(row.off[2]));
		else if (row.flops > 0)
			why = stringf("all %d flip-flop bits are ready for scan", int(row.flops));
		else
			why = "no flip-flop";
		const std::string &path = e.dc.instances_[row.ci].path;
		e.add_finding("dftscore", "module", row.ci, bit,
			      stringf("rank %d of %d, DFT score %.0f/100: %s; average controllability %.2f, average observability %.2f; %d "
				      "instance%s, the first is %s",
				      k + 1, int(worst.size()), row.score, why, row.t.controllability, row.t.observability, int(row.instances),
				      row.instances == 1 ? "" : "s", path.empty() ? "the top" : path),
			      {stringf("score %.0f", row.score)});
	}
}

} // namespace checkrtl
YOSYS_NAMESPACE_END
