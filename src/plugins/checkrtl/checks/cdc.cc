// checkrtl rules `cdc` and `rdc`: unsynchronized clock and reset domain
// crossings.
//
// The analysis is in clock_domains.h and is done on the whole design: every
// instance is examined with its clocks and resets traced to the design's
// roots and with the domains of whatever reaches its inputs.  This file turns
// the crossings into findings; the two rules differ only in which domains
// they talk about.
//
// A finding is placed on the register that captures the signal, in the module
// that declares it, and names the launching and capturing domains, a
// launching register, the instance, and what makes the capture illegal:
//
//   single_flop  captured directly by one flop, whose output is then used at
//                once instead of going through a second flop
//   logic        captured through combinational logic, as a condition, as an
//                enable or reset, or after a choice among sources
//   memory       (cdc) a memory written in one clock and read through a
//                clocked port in another
//
// Adjacent bits of a register with the same story are one finding.  The same
// crossing in several instances of a module is one finding that says how many.

#include <algorithm>
#include <map>

#include "../check.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

namespace {

struct CrossingCheck : Check {
	bool reset; // rdc; cdc otherwise
	explicit CrossingCheck(bool reset) : reset(reset) {}

	std::vector<Rule> rules() const override
	{
		if (reset)
			return {{"rdc", "a signal that crosses to another reset domain without a synchronizer"}};
		return {{"cdc", "a signal that crosses to another clock domain without a synchronizer"}};
	}

	void run(const CheckContext &context, const ModuleGraph &graph, Reporter &reporter) const override
	{
		const char *rule = reset ? "rdc" : "cdc";
		if (!context.enabled.count(rule) || context.cdc == nullptr)
			return;
		const DesignCdc &cdc = *context.cdc;

		// One crossing per bit and per instance.  Order them so that the bits
		// of one register in one instance are next to each other.
		std::vector<uint32_t> order;
		for (uint32_t i : cdc.crossings_in(&graph))
			if (cdc.crossings()[i].reset == reset)
				order.push_back(i);
		auto key = [&](uint32_t i) {
			const CdcCrossing &c = cdc.crossings()[i];
			RTLIL::SigBit dest = graph.sigbit(c.dest);
			return std::make_tuple(c.instance, graph.wire_base(dest.wire), int(c.kind), c.why, c.source, dest.offset);
		};
		std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return key(a) < key(b); });

		// Adjacent bits with the same story.
		struct Group {
			const CdcCrossing *first;
			RTLIL::Wire *wire;
			int lo, hi;
		};
		std::vector<Group> groups;
		for (uint32_t i : order) {
			const CdcCrossing &c = cdc.crossings()[i];
			RTLIL::SigBit dest = graph.sigbit(c.dest);
			Group *g = groups.empty() ? nullptr : &groups.back();
			bool same = g != nullptr && g->first->instance == c.instance && g->wire == dest.wire && dest.offset == g->hi + 1 &&
				    g->first->kind == c.kind && g->first->to == c.to && g->first->from == c.from && g->first->why == c.why &&
				    g->first->source == c.source;
			if (same)
				g->hi = dest.offset;
			else
				groups.push_back({&c, dest.wire, dest.offset, dest.offset});
		}

		// The same crossing in several instances of the module.
		struct Report {
			Finding finding;
			std::string first_path;
			int instances = 0;
		};
		std::vector<Report> reports;
		std::map<std::string, size_t> seen;
		for (auto &group : groups) {
			const CdcCrossing &c = *group.first;
			std::string from;
			for (DomainId domain : c.from)
				from += (from.empty() ? "" : ", ") + cdc.domain_name(domain, reset);
			std::string to = cdc.domain_name(c.to, reset);
			std::string what = c.source.empty() ? "a signal" : c.source;
			int bits = group.hi - group.lo + 1;
			Finding f{rule, "", graph.module(), group.wire, group.lo, group.hi, "", {}, "", 1, bits};
			const char *domain = reset ? "reset" : "clock";
			f.pins = {stringf("from %s %s", domain, from), stringf("to %s %s", domain, to)};
			if (!c.source.empty())
				f.pins.push_back("source " + c.source);
			// "in clock clk_b" / "reset by rst_b_n" / "with no asynchronous reset"
			std::string where = !reset ? "in clock " + to : c.to == kNoDomain ? "with no asynchronous reset" : "reset by " + to;
			std::string launched = reset ? "which " + from + " resets" : "from clock " + from;
			switch (c.kind) {
			case CdcCrossing::SingleFlop:
				f.kind = "single_flop";
				f.text = stringf("register %s captures %s, %s, with no synchronizer: %s", where, what, launched, c.why);
				break;
			case CdcCrossing::Logic:
				f.kind = "logic";
				f.text = stringf("register %s captures %s, %s, with no synchronizer: %s", where, what, launched, c.why);
				break;
			case CdcCrossing::Memory:
				f.kind = "memory";
				f.text = stringf("%s is written in clock %s and read through a port clocked by %s", what, from, to);
				break;
			}
			std::string id = stringf("%s|%d|%d|%s", group.wire->name.unescape(), group.lo, group.hi, f.text);
			auto it = seen.find(id);
			if (it == seen.end()) {
				seen[id] = reports.size();
				reports.push_back({std::move(f), cdc.instances()[c.instance].path, 1});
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

std::unique_ptr<Check> make_cdc_check() { return std::make_unique<CrossingCheck>(false); }
std::unique_ptr<Check> make_rdc_check() { return std::make_unique<CrossingCheck>(true); }

} // namespace checkrtl
YOSYS_NAMESPACE_END
