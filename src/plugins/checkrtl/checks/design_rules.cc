// checkrtl: the rules that work on the elaborated design.
//
// Their analyses run on every instance of the design, with its clocks and
// resets traced to the design's roots (clock_domains.h, clock_elab.h), and
// record one DesignFinding per bit and per instance.  This file turns those
// into the findings a user sees, the same way for every such rule:
//
//   * a finding is placed on a wire of the module that declares it;
//   * adjacent bits of a wire with the same story are one finding;
//   * the same finding in several instances of a module is one finding that
//     names the first instance and says how many there are.

#include <algorithm>
#include <map>

#include "kernel/sigtools.h"

#include "../check.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

namespace {

// Where the registers of a module are written: for each bit a clocked block
// assigns or a flip-flop cell drives, the location of that block or cell.
struct RegisterSources {
	SigMap sigmap;
	dict<RTLIL::SigBit, int> of_bit;
	std::vector<std::string> srcs;

	explicit RegisterSources(RTLIL::Module *module) : sigmap(module)
	{
		auto add = [&](const RTLIL::SigSpec &sig, const std::string &src) {
			if (src.empty())
				return;
			srcs.push_back(src.substr(0, src.find('|')));
			for (auto &bit : sigmap(sig))
				if (bit.wire != nullptr)
					of_bit.emplace(bit, int(srcs.size()) - 1);
		};
		for (auto &it : module->processes)
			for (auto sync : it.second->syncs)
				if (sync->type != RTLIL::STa && sync->type != RTLIL::STi && sync->type != RTLIL::STg)
					for (auto &action : sync->actions)
						add(action.first, it.second->get_src_attribute());
		for (auto cell : module->cells())
			if (cell->hasPort(ID::Q) && cell->hasPort(ID::D))
				add(cell->getPort(ID::Q), cell->get_src_attribute());
	}

	std::string of(RTLIL::Wire *wire, int offset) const
	{
		auto it = of_bit.find(sigmap(RTLIL::SigBit(wire, offset)));
		return it == of_bit.end() ? std::string() : srcs[it->second];
	}
};

struct DesignRuleCheck : Check {
	std::string rule, description;
	DesignRuleCheck(const std::string &rule, const std::string &description) : rule(rule), description(description) {}

	std::vector<Rule> rules() const override { return {{rule, description}}; }

	void run(const CheckContext &context, const ModuleGraph &graph, Reporter &reporter) const override
	{
		if (!context.enabled.count(rule) || context.cdc == nullptr)
			return;
		const DesignCdc &cdc = *context.cdc;

		// One record per bit and per instance.  Order them so that the bits
		// of one wire in one instance are next to each other.
		std::vector<uint32_t> order;
		for (uint32_t i : cdc.findings_in(&graph))
			if (cdc.findings()[i].rule == rule)
				order.push_back(i);
		auto key = [&](uint32_t i) {
			const DesignFinding &f = cdc.findings()[i];
			RTLIL::SigBit dest = graph.sigbit(f.dest);
			return std::make_tuple(f.instance, graph.wire_base(dest.wire), f.kind, f.text, dest.offset);
		};
		std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return key(a) < key(b); });

		struct Group {
			const DesignFinding *first;
			RTLIL::Wire *wire;
			int lo, hi;
		};
		std::vector<Group> groups;
		for (uint32_t i : order) {
			const DesignFinding &f = cdc.findings()[i];
			RTLIL::SigBit dest = graph.sigbit(f.dest);
			Group *g = groups.empty() ? nullptr : &groups.back();
			if (g != nullptr && g->first->instance == f.instance && g->wire == dest.wire && dest.offset == g->hi + 1 &&
			    g->first->kind == f.kind && g->first->text == f.text)
				g->hi = dest.offset;
			else
				groups.push_back({&f, dest.wire, dest.offset, dest.offset});
		}

		// The same finding in several instances of the module.
		struct Report {
			Finding finding;
			std::string first_path;
			int instances = 0;
		};
		std::vector<Report> reports;
		std::map<std::string, size_t> seen;
		std::unique_ptr<RegisterSources> registers;
		if (!groups.empty())
			registers = std::make_unique<RegisterSources>(graph.module());
		for (auto &group : groups) {
			const DesignFinding &d = *group.first;
			int bits = group.hi - group.lo + 1;
			Finding f{rule, d.kind, graph.module(), group.wire, group.lo, group.hi, d.text, d.pins, "", 1, bits};
			f.source_src = d.source_src;
			f.register_src = registers->of(group.wire, group.lo);
			std::string id = stringf("%s|%d|%d|%s|%s", group.wire->name.unescape(), group.lo, group.hi, d.kind, d.text);
			auto it = seen.find(id);
			if (it == seen.end()) {
				seen[id] = reports.size();
				reports.push_back({std::move(f), cdc.instances()[d.instance].path, 1});
			} else {
				reports[it->second].instances++;
			}
		}

		for (auto &report : reports) {
			if (!report.first_path.empty()) {
				report.finding.pins.push_back("instance " + report.first_path);
				report.finding.text += report.instances == 1
							       ? stringf(" (in instance %s)", report.first_path)
							       : stringf(" (in %d instances, the first is %s)", report.instances, report.first_path);
			}
			reporter.report(std::move(report.finding));
		}
	}
};

} // namespace

std::vector<std::unique_ptr<Check>> make_design_rule_checks()
{
	std::vector<std::unique_ptr<Check>> checks;
	auto add = [&](const char *rule, const char *description) { checks.push_back(std::make_unique<DesignRuleCheck>(rule, description)); };
	add("cdc", "a signal that crosses to another clock domain without a synchronizer");
	add("rdc", "a signal that crosses to another reset domain without a synchronizer");
	add("rstsync", "an asynchronous reset that reaches flip-flops without a reset synchronizer of their clock");
	add("clkdata", "a clock sampled as data, or a clock computed from register outputs");
	add("rstclk", "an asynchronous set or reset that is also used as a clock");
	add("rstglitch", "an asynchronous reset computed from two or more register outputs");
	add("rstmix", "one reset signal used with both polarities in a module");
	add("rststyle", "reset styles mixed in one module: asynchronous and synchronous, or active high and active low (only with -rule rststyle)");
	add("clkedge", "flip-flops on both edges of one clock in a module");
	add("dftclk", "a flip-flop clock that is not one input of the design in test mode: generated, gated or internal (only with -rule or -testmode)");
	add("dftrst", "an asynchronous reset that is not one input of the design in test mode: generated, gated or internal (only with -rule or -testmode)");
	add("dftx", "an unknown value that a flip-flop captures in test mode: a memory output, a black box output, an undriven net, an assigned x (only with -rule or -testmode)");
	add("dftlatch", "a latch that holds data: not a scan cell (only with -rule or -testmode)");
	add("dfttri", "a tri-state driver whose enable depends on registers: contention while a scan chain shifts (only with -rule or -testmode)");
	add("dftpulse", "a clock or an asynchronous reset in whose logic a signal arrives by more than one path: a pulse generator (only with -rule or -testmode)");
	add("dftscan", "every register that cannot go in a scan chain as it is, with why: its clock or its asynchronous reset (only with -rule or -testmode)");
	add("dftnoreset", "a register with no reset and no power-up value, data registers included: unknown until it is written (only with -rule or -testmode)");
	add("dftscore", "the DFT score of the design and its lowest modules: scan rule offences, average controllability and observability (only with -rule or -testmode)");
	add("xctrl", "a register with no reset that decides what a reset register captures, or what it captures itself (only with -rule xctrl)");
	add("rstenable", "a register with no reset written in the block of registers that have one (only with -rule rstenable)");
	add("clkgate", "a clock gated by an enable that no latch holds, or that the wrong latch holds");
	add("looppath", "a clock or an asynchronous reset that goes through a combinational loop");
	add("reconv", "signals synchronized separately from one clock domain and then combined");
	add("cdcbus", "bits of a bus synchronized one by one and then looked at together");
	add("cdcdup", "one signal synchronized into one clock in more than one place");
	add("oneclock", "a module below the top with registers in more than one clock (only with -rule oneclock)");
	add("cdcpulse", "a signal synchronized into a clock too slow to see a one-cycle pulse, with nothing coming back (only with -rule cdcpulse and -sdc)");
	add("depth", "a combinational path with more levels of logic than -max-depth");
	add("connspec", "a connection required or forbidden by the -connections file");
	add("power", "an output of a switchable power domain used with no isolation cell");
	add("sdc", "the design does not match its constraint file (-sdc), which is the reference");
	return checks;
}

} // namespace checkrtl
YOSYS_NAMESPACE_END
