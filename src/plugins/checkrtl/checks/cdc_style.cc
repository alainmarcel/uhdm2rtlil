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

// `cdcdup`: one signal synchronized into one clock in more than one place
// (Golson, "Synchronization and Metastability", SNUG 2014, figure 9: "broken
// synchronizer, do not build this").  Each synchronizer settles on its own:
// when the signal changes near a clock edge, one can come out with the old
// value and the other with the new one, and for a cycle the two copies
// disagree.  Synchronize once and send the result to every place that needs
// it.  One finding per signal and receiving clock, on the second synchronizer.
void cdcdup_finish(DesignCdc::Elab &e)
{
	// By the launching BIT: the name of a source that comes through a port is
	// the name of its wire, and two bits of a bus (the two halves of a
	// differential pair) are not one signal.
	std::map<std::pair<int64_t, DomainId>, std::vector<uint32_t>> by_source;
	for (uint32_t t = 0; t < e.tags.size(); t++)
		if (e.tags[t].launch >= 0)
			by_source[{e.tags[t].launch, e.tags[t].to}].push_back(t);
	for (auto &it : by_source) {
		// The same synchronizer in the same place is one synchronizer.
		std::set<std::pair<uint32_t, BitId>> places;
		std::vector<uint32_t> distinct;
		for (uint32_t t : it.second)
			if (places.insert({e.tags[t].instance, e.tags[t].bit}).second)
				distinct.push_back(t);
		if (distinct.size() < 2)
			continue;
		const DesignCdc::Elab::SyncTag &first = e.tags[distinct[0]], &second = e.tags[distinct[1]];
		const ModuleGraph &g = e.dc.instances_[first.instance].seq->graph();
		std::string other = e.qualified(first.instance, DesignCdc::Elab::bit_name(g.sigbit(first.bit)));
		e.add_finding("cdcdup", "duplicate", second.instance, second.bit,
			      stringf("%s is synchronized into clock %s in %d places (another is %s): the copies settle separately and can "
				      "disagree for a cycle. Synchronize it once and use that everywhere",
				      first.source, e.dc.domain_name(it.first.second), int(distinct.size()), other),
			      {"source " + first.source, "to clock " + e.dc.domain_name(it.first.second)});
	}
}

} // namespace checkrtl
YOSYS_NAMESPACE_END
