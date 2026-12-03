// checkrtl rules `oneclock` and `cdcpulse`: two guidelines of clock domain
// crossing design that are about how a design is organised, not about a
// path that is wrong.  Neither runs unless it is named with -rule.
//
// `oneclock`: a module has one clock.  The crossings of the design are then
// at module boundaries, where a synchronizer module (which has the clock it
// synchronizes into, and no other) or a FIFO takes them, and static timing
// analysis has one clock to look at in each module.  A module below the top
// with registers in two clocks or more is a finding, unless it is a
// synchronizer module (-sync-modules): those are where two clocks are meant
// to meet.
//
// `cdcpulse`: a two-flop synchronizer passes a level, not an event.  A signal
// that is high for one cycle of its own clock is only sure to be seen when
// that cycle is at least one and a half periods of the clock it goes to: the
// three-edge rule.  Otherwise the sender has to hold it until it is known
// to have arrived, which takes a signal coming back.  With the clock periods
// of the constraint file (-sdc): a synchronizer from a clock whose period is
// less than 1.5 times that of the clock it goes to, with nothing
// synchronized the other way between the two clocks, is a finding.

#include "../clock_elab.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

void oneclock_instance(DesignCdc::Elab &e, uint32_t ci)
{
	using Elab = DesignCdc::Elab;
	const DesignCdc::Instance &inst = e.dc.instances_[ci];
	if (inst.parent < 0 || inst.trusted)
		return;
	const ModuleSeq *seq = inst.seq;
	std::map<DomainId, std::pair<uint32_t, size_t>> clocks; // first register, bits
	for (uint32_t r = 0; r < seq->regs().size(); r++) {
		DomainId clock = e.ctx[ci].reg_domain[Elab::CLOCK][r];
		if (clock == kNoDomain)
			continue;
		auto it = clocks.emplace(clock, std::make_pair(r, size_t(0))).first;
		it->second.second++;
	}
	if (clocks.size() < 2)
		return;
	// The finding goes on a register of the clock with the fewest: the
	// one that is likelier not to belong.
	uint32_t where = 0;
	size_t fewest = SIZE_MAX;
	std::string names;
	for (auto &it : clocks) {
		names += stringf("%s%s (%d bit%s)", names.empty() ? "" : ", ", e.dc.domain_name(it.first), int(it.second.second),
				 it.second.second == 1 ? "" : "s");
		if (it.second.second < fewest) {
			fewest = it.second.second;
			where = it.second.first;
		}
	}
	e.add_finding("oneclock", "module", ci, seq->regs()[where].q,
		      stringf("the module has registers in %d clocks: %s. With one clock per module, crossings are at module boundaries, "
			      "in synchronizer modules",
			      int(clocks.size()), names));
}

void cdcpulse_finish(DesignCdc::Elab &e)
{
	if (!e.sdc_bound || e.dc.sdc == nullptr)
		return;
	auto period = [&](DomainId d) {
		if (d == kNoDomain || d >= e.sdc_domain_clock.size() || e.sdc_domain_clock[d] < 0)
			return 0.0;
		return e.dc.sdc->clocks[e.sdc_domain_clock[d]].period;
	};
	std::set<std::pair<DomainId, DomainId>> pairs;
	for (auto &tag : e.tags)
		pairs.insert({tag.from, tag.to});
	for (auto &tag : e.tags) {
		double from = period(tag.from), to = period(tag.to);
		if (from <= 0 || to <= 0 || from >= 1.5 * to || pairs.count({tag.to, tag.from}))
			continue;
		e.add_finding("cdcpulse", "open_loop", tag.instance, tag.bit,
			      stringf("synchronizer takes %s from clock %s (period %g) into clock %s (period %g), and nothing is synchronized "
				      "back: a value held for one cycle of %s is shorter than 1.5 periods of %s and can be missed. Hold it for "
				      "three edges of the receiving clock, or until it is acknowledged",
				      tag.source, e.dc.domain_name(tag.from), from, e.dc.domain_name(tag.to), to, e.dc.domain_name(tag.from),
				      e.dc.domain_name(tag.to)),
			      {"from clock " + e.dc.domain_name(tag.from), "to clock " + e.dc.domain_name(tag.to), "source " + tag.source});
	}
}

} // namespace checkrtl
YOSYS_NAMESPACE_END
