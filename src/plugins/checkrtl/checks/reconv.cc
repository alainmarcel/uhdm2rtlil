// checkrtl rule `reconv`: reconvergence of synchronized signals.
//
// A synchronizer makes a signal safe to sample, not on time: it settles after
// two or three cycles, and which cycle depends on how the edges fall.  Two
// signals that left one clock domain together, went through two separate
// synchronizers, and are combined again on the other side can therefore
// arrive in different cycles, and the logic that combines them sees a value
// that never existed at the source.
//
// The clock domain analysis remembers what comes out of every legal
// synchronizer (the last flop of a back-to-back chain, or an output of a
// synchronizer module) and carries that identity through combinational logic
// and module ports.  A register that captures a function of two or more
// synchronized signals from the same source domain is a finding.
//
// `cdcbus` is the same problem inside one signal: the bits of a bus go
// through a synchronizer each and are then looked at together (compared,
// decoded, added).  That is only safe when the bus changes one bit at a time,
// which is what a Gray-coded pointer does and what the structure cannot show.
// A bus that is synchronized bit by bit and merely passed on as a bus is not
// reported: nothing has combined its bits yet.

#include "../clock_elab.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

// `a_bus [3]` -> `a_bus`: the signal a synchronized bit belongs to.
std::string synchronized_wire(const std::string &source)
{
	size_t bracket = source.rfind(" [");
	return bracket == std::string::npos ? source : source.substr(0, bracket);
}

void reconv_instance(DesignCdc::Elab &e, uint32_t ci, const ElabLaunch &synced)
{
	using Elab = DesignCdc::Elab;
	const ModuleSeq *seq = e.dc.instances_[ci].seq;
	for (uint32_t r = 0; r < seq->regs().size(); r++) {
		const ModuleSeq::Reg &reg = seq->regs()[r];
		DomainId clock = e.ctx[ci].reg_domain[Elab::CLOCK][r];
		if (reg.d == Elab::none || clock == kNoDomain)
			continue;
		// The synchronized signals this register depends on, by source domain.
		std::map<DomainId, std::vector<uint32_t>> by_source;
		for (DomainId tag : e.sets[synced.set[reg.d]])
			if (e.tags[tag].to == clock)
				by_source[e.tags[tag].from].push_back(tag);
		for (auto &it : by_source) {
			if (it.second.size() < 2)
				continue;
			std::set<std::string> wires;
			std::string names;
			int shown = 0;
			for (uint32_t tag : it.second) {
				wires.insert(synchronized_wire(e.tags[tag].source));
				if (++shown <= 4)
					names += (names.empty() ? "" : ", ") + e.tags[tag].source;
			}
			if (int(it.second.size()) > 4)
				names += stringf(" and %d more", int(it.second.size()) - 4);
			std::string from = it.first == kNoDomain ? "another clock" : "clock " + e.dc.domain_name(it.first);
			if (wires.size() < 2) {
				// Every one of them is a bit of the same signal.
				e.add_finding("cdcbus", "recombined", ci, reg.q,
					      stringf("register combines %d bits of %s that were synchronized one by one from %s into clock %s: unless "
						      "the bus changes one bit at a time (Gray code), it can be seen with old and new bits mixed",
						      int(it.second.size()), *wires.begin(), from, e.dc.domain_name(clock)),
					      {"bus " + *wires.begin(), "from " + from});
				continue;
			}
			e.add_finding("reconv", "reconvergence", ci, reg.q,
				      stringf("register combines %d signals that were synchronized separately from %s into clock %s (%s): they can "
					      "arrive in different cycles",
					      int(it.second.size()), from, e.dc.domain_name(clock), names),
				      {"from " + from, "signals " + names});
		}
	}
}

} // namespace checkrtl
YOSYS_NAMESPACE_END
