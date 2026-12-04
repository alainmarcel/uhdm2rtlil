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
//  * `constant` (clocks, with -testmode): test mode switches the clock off.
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
			} else if (which == 0 && e.dc.testmode && trace.roots.empty() && trace.dividers.empty()) {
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
		bool score = e.wants("dftscore");
		for (uint32_t r = 0; r < seq->regs().size(); r++) {
			auto &reg = seq->regs()[r];
			if (reg.clock != Elab::none && (score || e.wants("dftclk"))) {
				std::string id = classify(reg.clock, 0, reg.q);
				if (!id.empty()) {
					causes[0][id].bits++;
					e.dc.dft_offenders[0][seq].insert(r);
				}
			}
			if (score || e.wants("dftrst"))
				for (CombNode control : reg.async)
					if (control != Elab::none) {
						std::string id = classify(control, 1, reg.q);
						if (!id.empty()) {
							causes[1][id].bits++;
							e.dc.dft_offenders[1][seq].insert(r);
						}
					}
		}
	}

	for (int which = 0; which < 2; which++)
		for (auto &it : causes[which]) {
			const Cause &c = it.second;
			bool by_register = it.first.size() > 4 && it.first.compare(it.first.size() - 4, 4, ":reg") == 0;
			const char *what = which == 0 ? "clocked by a clock" : "asynchronously reset by a signal";
			std::string how;
			if (c.kind == "generated")
				how = stringf("made by the register%s %s", c.names.find(',') == std::string::npos ? "" : "s", c.names);
			else if (c.kind == "constant")
				how = "that is constant in test mode";
			else if (c.kind == "internal")
				how = stringf("that starts at %s, which is not an input of the design", c.names);
			else if (by_register)
				how = stringf("that also depends on the register%s %s", c.names.find(',') == std::string::npos ? "" : "s", c.names);
			else
				how = stringf("that depends on several signals (%s)", c.names);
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
			row.t = module_testability(seq->graph());
			row.off_any = std::min(row.off_any, row.flops);
			if (row.flops > 0)
				row.scan = 1.0 - double(row.off_any) / double(row.flops);
			row.score = 100.0 * (0.5 * row.scan + 0.25 * row.t.controllability + 0.25 * row.t.observability);
			rows.push_back(row);
		}
		rows[it->second].instances++;
	}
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
