// checkrtl rule `cdc`: unsynchronized clock domain crossings.
//
// The analysis is in clock_domains.h: registers and their clock domains, the
// launch domains of every signal, and which captures are legal synchronizers.
// This file turns the crossings it found into findings.
//
// A finding is placed on the register that captures the signal (or on the
// signal that enters a child instance), and names the launching and capturing
// clocks, a launching register, and what makes the capture illegal:
//
//   single_flop     captured directly by one flop, whose output is then used
//                   at once instead of going through a second flop
//   logic           captured through combinational logic, as a condition, as
//                   an enable or reset, or after a choice among sources
//   instance_input  enters a child instance that captures it without a
//                   synchronizer
//   memory          a memory written in one clock and read through a clocked
//                   port in another
//
// Adjacent bits of a register with the same story are one finding.

#include "../check.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

namespace {

std::string net_name(const ModuleGraph &graph, CombNode node)
{
	RTLIL::SigBit best;
	for (BitId bit : graph.net_bits(NetId(node))) {
		RTLIL::SigBit sig = graph.sigbit(bit);
		if (best.wire == nullptr || (sig.wire->name.isPublic() && !best.wire->name.isPublic()))
			best = sig;
	}
	return best.wire->name.unescape();
}

struct CdcCheck : Check {
	std::vector<Rule> rules() const override
	{
		return {{"cdc", "a signal that crosses to another clock domain without a synchronizer"}};
	}

	void run(const CheckContext &context, const ModuleGraph &graph, Reporter &reporter) const override
	{
		if (!context.enabled.count("cdc") || context.clocks == nullptr)
			return;
		const ModuleClocks *clocks = context.clocks->of(&graph);
		if (clocks == nullptr)
			return;

		// Crossings on adjacent bits of one wire with the same story.
		struct Group {
			const CdcCrossing *first;
			RTLIL::Wire *wire;
			int lo, hi;
			std::string source;
		};
		std::vector<Group> groups;
		for (auto &crossing : clocks->crossings()) {
			RTLIL::SigBit dest = graph.sigbit(crossing.dest);
			std::string source;
			if (crossing.source != CombNode(-1)) {
				source = clocks->source_label(crossing.source);
				if (source.empty())
					source = net_name(graph, crossing.source);
			}
			Group *group = groups.empty() ? nullptr : &groups.back();
			bool same = group != nullptr && group->wire == dest.wire && dest.offset == group->hi + 1 &&
				    group->first->kind == crossing.kind && group->first->to == crossing.to &&
				    group->first->from == crossing.from && group->first->instance == crossing.instance &&
				    group->first->port == crossing.port && group->first->why == crossing.why && group->source == source;
			if (same)
				group->hi = dest.offset;
			else
				groups.push_back({&crossing, dest.wire, dest.offset, dest.offset, source});
		}

		for (auto &group : groups) {
			const CdcCrossing &c = *group.first;
			std::string from;
			for (DomainId domain : c.from)
				from += (from.empty() ? "" : ", ") + clocks->domain_name(domain);
			std::string to = clocks->domain_name(c.to);
			std::string what = group.source.empty() ? "a signal" : group.source;
			int bits = group.hi - group.lo + 1;
			Finding f{"cdc", "", graph.module(), group.wire, group.lo, group.hi, "", {}, "", 1, bits};
			f.pins = {"from clock " + from, "to clock " + to};
			if (!group.source.empty())
				f.pins.push_back("source " + group.source);
			switch (c.kind) {
			case CdcCrossing::SingleFlop:
				f.kind = "single_flop";
				f.text = stringf("register in clock %s captures %s from clock %s with no synchronizer: %s", to, what, from, c.why);
				break;
			case CdcCrossing::Logic:
				f.kind = "logic";
				f.text = stringf("register in clock %s captures %s from clock %s with no synchronizer: %s", to, what, from, c.why);
				break;
			case CdcCrossing::Memory:
				f.kind = "memory";
				f.text = stringf("%s is written in clock %s and read through a port clocked by %s", what, from, to);
				break;
			case CdcCrossing::InstanceInput:
				f.kind = "instance_input";
				f.text = stringf("signal from clock %s enters instance %s (%s) on port %s, which captures it in clock %s with no synchronizer",
						 from, c.instance->name.unescape(), c.instance->type.unescape(), graph.module()->twines().unescaped_str(c.port),
						 to);
				break;
			}
			reporter.report(std::move(f));
		}
	}
};

} // namespace

std::unique_ptr<Check> make_cdc_check() { return std::make_unique<CdcCheck>(); }

} // namespace checkrtl
YOSYS_NAMESPACE_END
