// checkrtl: the elaboration behind DesignCdc.  Internal: included by
// clock_domains.cc and by the rule files that work on the elaborated design.
// See clock_domains.h for what it computes.

#ifndef CHECKRTL_CLOCK_ELAB_H
#define CHECKRTL_CLOCK_ELAB_H

#include <functional>
#include <algorithm>
#include <unordered_map>
#include <unordered_set>

#include "check.h"
#include "clock_domains.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

inline void add_all(std::vector<uint32_t> &into, const std::vector<uint32_t> &from)
{
	// Both are sorted: merge, do not sort again.
	if (from.empty())
		return;
	size_t middle = into.size();
	into.insert(into.end(), from.begin(), from.end());
	std::inplace_merge(into.begin(), into.begin() + middle, into.end());
	into.erase(std::unique(into.begin(), into.end()), into.end());
}

// The launch domains of every node of one instance.
// The launching register or memory behind a net that another instance drives,
// one per domain the net carries.  A bus of
// one instance collects registers of several clocks; a finding about one of
// them must not name a register of another.
using LaunchLabels = std::vector<std::pair<DomainId, std::string>>;

struct ElabLaunch {
	std::vector<uint32_t> set; // per node: index into sets
	std::vector<bool> point;   // the node is the untouched output of a launching register
	// A name to report instead of the node's own: "memory mem" for read
	// data, the design-level name of a register in another instance.
	std::unordered_map<CombNode, LaunchLabels> label;
};

// --- rules implemented in their own file -----------------------------------
// `*_instance` is called for every instance that is not inside a trusted
// synchronizer, with its launch domains; `*_finish` once at the end.

// checks/rstsync.cc
void rstsync_instance(DesignCdc::Elab &e, uint32_t ci, const ElabLaunch &clocks);
void rstsync_finish(DesignCdc::Elab &e);

// checks/clock_rules.cc
void clkdata_instance(DesignCdc::Elab &e, uint32_t ci);
void clkdata_finish(DesignCdc::Elab &e);
void rstclk_run(DesignCdc::Elab &e);
void clkgate_instance(DesignCdc::Elab &e, uint32_t ci);
void looppath_instance(DesignCdc::Elab &e, uint32_t ci);

// checks/connspec.cc
void connspec_run(DesignCdc::Elab &e);
// checks/sdc_check.cc
void sdc_bind(DesignCdc::Elab &e);
void sdc_finish(DesignCdc::Elab &e);
bool sdc_asynchronous(const checkrtl_sdc::Sdc &sdc, const std::string &a, const std::string &b);
bool sdc_clock_cut(const checkrtl_sdc::Sdc &sdc, const std::string &from, const std::string &to);

// checks/power.cc
void power_run(DesignCdc::Elab &e);

// checks/depth.cc
void depth_run(DesignCdc::Elab &e, int max_depth);

// checks/reconv.cc
std::vector<uint32_t> gray_registers(const ModuleSeq *seq);
void reconv_instance(DesignCdc::Elab &e, uint32_t ci, const ElabLaunch &synced);
void qualified_instance(DesignCdc::Elab &e, uint32_t ci, const ElabLaunch &synced);
void oneclock_instance(DesignCdc::Elab &e, uint32_t ci);
void reset_rules_instance(DesignCdc::Elab &e, uint32_t ci);
void reset_rules_finish(DesignCdc::Elab &e);
void cdcpulse_finish(DesignCdc::Elab &e);
void cdcdup_finish(DesignCdc::Elab &e);
void dft_run(DesignCdc::Elab &e);
void dftx_run(DesignCdc::Elab &e);
void dftscore_run(DesignCdc::Elab &e);
void dft_structures_run(DesignCdc::Elab &e);

struct DesignCdc::Elab {
	DesignCdc &dc;
	static constexpr CombNode none = CombNode(-1);
	using Trace = ModuleSeq::Trace;
	// Index of the two analyses in every [2] below.
	// TAG is not a domain analysis: it carries, through combinational logic
	// and module ports, the identity of each synchronized signal.
	enum { CLOCK = 0, RESET = 1, TAG = 2 };

	// A signal that came out of a synchronizer.
	struct SyncTag {
		DomainId from, to;  // clock domains; `from` is kNoDomain when unknown
		std::string source; // the launching register, by design name
		uint32_t instance = 0; // where it comes out
		BitId bit = 0;
		// The launching register's bit, as a global root; -1 when it is not
		// known (it comes through a port from logic, and only the name of a
		// wire is known).
		int64_t launch = -1;
		// The launching register only follows its asynchronous reset (its
		// data input is a constant): the synchronized signal is a reset.
		bool reset_flag = false;
	};
	std::vector<SyncTag> tags;

	// A single-flop clock crossing, kept until the synchronized signals are
	// known: one whose enable was synchronized from the clock of the data
	// is a multi-cycle path formulation (checks/reconv.cc).
	struct SingleFlop {
		uint32_t instance, reg;
		size_t finding; // index into the findings
		std::vector<DomainId> from;
		DomainId to;
		std::vector<CombNode> skip; // the tests of its asynchronous reset
		// The data goes through logic on the way (a read multiplexer over
		// registers of the other clock): taken only under an enable.
		bool logic = false;
	};
	std::vector<SingleFlop> single_flops;
	// The design names of the registers that hold a Gray code.
	bool gray_known = false;
	std::set<std::string> gray_names;

	// A net traced to the design's roots.
	struct GTrace {
		std::vector<uint32_t> roots;    // global root ids
		std::vector<uint32_t> dividers; // global ids of the dividing registers
		std::vector<uint32_t> direct;   // the roots reached without going through a register
		std::vector<uint32_t> held;     // of dividers: reached only behind a latch (clock gate enables)
		bool through_logic = false;
		bool through_loop = false;
		bool logic_then_register = false; // computed from register outputs
		bool has_direct_root = false;     // reaches a root without going through a register
		bool all_direct = false;          // ... and reaches none through a register
	};

	// One copy of each distinct trace: the nets of an instance, and the
	// instances of a module, share most of theirs.
	std::deque<GTrace> gtrace_store;
	std::unordered_map<uint64_t, std::vector<const GTrace *>> gtrace_by_hash;
	const GTrace *shared(GTrace &&t)
	{
		uint64_t hash = 1469598103934665603ull;
		auto mix = [&](uint64_t v) { hash = (hash ^ v) * 1099511628211ull; };
		for (auto set : {&t.roots, &t.dividers, &t.direct, &t.held}) {
			mix(set->size());
			for (uint32_t id : *set)
				mix(id);
		}
		auto flags = [](const GTrace &g) {
			return (g.through_logic ? 1 : 0) | (g.through_loop ? 2 : 0) | (g.logic_then_register ? 4 : 0) |
			       (g.has_direct_root ? 8 : 0) | (g.all_direct ? 16 : 0);
		};
		mix(flags(t));
		std::vector<const GTrace *> &same_hash = gtrace_by_hash[hash];
		for (const GTrace *other : same_hash)
			if (other->roots == t.roots && other->dividers == t.dividers && other->direct == t.direct &&
			    other->held == t.held && flags(*other) == flags(t))
				return other;
		for (auto set : {&t.roots, &t.dividers, &t.direct, &t.held})
			set->shrink_to_fit();
		gtrace_store.push_back(std::move(t));
		same_hash.push_back(&gtrace_store.back());
		return same_hash.back();
	}

	// Per instance.
	struct Ctx {
		std::vector<int> children; // by index in seq->insts()
		std::map<std::pair<uint32_t, int>, const GTrace *> groots; // (local root, mode) -> design level
		std::set<std::pair<uint32_t, int>> groots_busy;
		std::map<std::pair<CombNode, int>, const GTrace *> gtraces; // (net, mode) -> design level
		std::vector<DomainId> reg_domain[2];
		// What arrives on / leaves by each port bit: (set of domains, and
		// whether the value is an untouched copy of a launching register).
		std::unordered_map<BitId, std::pair<uint32_t, bool>> in_seed[3], out_seed[3];
		// The name, in the design, of a launching register behind each of
		// those port bits: a report inside this instance can then name it.
		std::unordered_map<BitId, LaunchLabels> in_label[3], out_label[3];
		// Where synchronized signals start in this instance: (net, tag).
		std::vector<std::pair<CombNode, uint32_t>> tag_seeds;
	};
	std::vector<Ctx> ctx;

	std::map<std::string, uint32_t> root_ids;
	std::map<std::string, size_t> sync_reset_ids;
	std::set<uint32_t> clock_candidates; // global roots that are the only root of some clock
	std::map<std::vector<uint32_t>, DomainId> domain_ids[2];
	std::vector<std::vector<DomainId>> sets; // interned sets of domains; sets[0] is empty
	std::map<std::vector<DomainId>, uint32_t> set_ids;
	std::unordered_map<uint64_t, uint32_t> union_memo;

	// Per reset domain: some other reset domain is not reset along with it.
	std::vector<bool> partial_reset;
	// Report every reset crossing into a flop with no asynchronous reset.
	bool all_unreset = false;
	// The rules to run, and `-all`.
	std::set<std::string> enabled;
	bool report_all = false;
	bool wants(const char *rule) const { return enabled.count(rule) != 0; }

	explicit Elab(DesignCdc &dc) : dc(dc) { set_id({}); }

	void find_partial_resets()
	{
		const std::vector<DomainInfo> &resets = dc.domains_[RESET];
		partial_reset.assign(resets.size(), false);
		for (size_t s = 0; s < resets.size(); s++)
			for (size_t t = 0; t < resets.size(); t++)
				if (!std::includes(resets[t].roots.begin(), resets[t].roots.end(), resets[s].roots.begin(), resets[s].roots.end()))
					partial_reset[s] = true;
	}

	// --------------------------------------------------------- instances
	void add_instance(const ModuleSeq *seq, int parent, uint32_t inst, const std::string &path, bool trusted)
	{
		uint32_t index = uint32_t(dc.instances_.size());
		dc.instances_.push_back(Instance{seq, parent, inst, path, trusted});
		ctx.emplace_back();
		ctx[index].children.assign(seq->insts().size(), -1);
		for (uint32_t i = 0; i < seq->insts().size(); i++) {
			const ModuleSeq::Inst &child = seq->insts()[i];
			ctx[index].children[i] = int(dc.instances_.size());
			add_instance(child.child, int(index), i, (path.empty() ? "" : path + ".") + child.cell->name.unescape(),
				     trusted || child.is_sync);
		}
	}

	// ------------------------------------------------------- global roots
	// (ci, bit): where the root is in the design, for a rule that reports it.
	uint32_t global_root(const std::string &name, uint32_t ci, BitId bit)
	{
		auto it = root_ids.find(name);
		if (it != root_ids.end())
			return it->second;
		dc.root_sites_.push_back({ci, bit});
		dc.root_names_.push_back(name);
		return root_ids[name] = uint32_t(dc.root_names_.size() - 1);
	}

	static std::string bit_name(const RTLIL::SigBit &bit)
	{
		std::string name = log_signal(bit);
		return name.rfind("\\", 0) == 0 ? name.substr(1) : name;
	}

	std::string qualified(uint32_t ci, const std::string &name) const
	{
		const std::string &path = dc.instances_[ci].path;
		return path.empty() ? name : path + "." + name;
	}

	// The best name of the net of `bit` in instance `ci`, as a global root.
	uint32_t named_root(uint32_t ci, BitId bit_id)
	{
		const ModuleGraph &g = dc.instances_[ci].seq->graph();
		RTLIL::SigBit best = g.sigbit(bit_id);
		for (BitId bit : g.net_bits(g.net(bit_id)))
			if (g.sigbit(bit).wire->name.isPublic() && !best.wire->name.isPublic())
				best = g.sigbit(bit);
		return global_root(qualified(ci, bit_name(best)), ci, g.bit_id(best));
	}

	// One local root of an instance at design level: up through the port
	// connections of the instance above, down into the instances below.
	const GTrace &groot(uint32_t ci, uint32_t local, Trace mode)
	{
		static const GTrace empty;
		auto key = std::make_pair(local, int(mode));
		auto memo = ctx[ci].groots.find(key);
		if (memo != ctx[ci].groots.end())
			return *memo->second;
		if (!ctx[ci].groots_busy.insert(key).second)
			return empty;
		const Instance inst = dc.instances_[ci];
		const ModuleSeq::LocalRoot r = inst.seq->root(local);
		GTrace result;
		if (r.kind == ModuleSeq::LocalRoot::Internal) {
			result.roots = result.direct = {named_root(ci, r.bit)};
			result.has_direct_root = result.all_direct = true;
		} else if (r.kind == ModuleSeq::LocalRoot::Register) {
			result.dividers = {named_root(ci, r.bit)};
		} else if (r.kind == ModuleSeq::LocalRoot::Child) {
			int child = ctx[ci].children[r.inst];
			if (child >= 0)
				result = groot(uint32_t(child), r.child_root, mode);
		} else if (inst.parent < 0) {
			result.roots = result.direct = {global_root(qualified(ci, bit_name(inst.seq->graph().sigbit(r.bit))), ci, r.bit)};
			result.has_direct_root = result.all_direct = true;
		} else {
			// A pin of this instance: it is whatever the instance above
			// connects to it.
			const ModuleSeq *pseq = dc.instances_[inst.parent].seq;
			RTLIL::Cell *cell = pseq->insts()[inst.inst].cell;
			RTLIL::SigBit port_bit = inst.seq->graph().sigbit(r.bit);
			bool connected = false;
			if (cell->hasPort(port_bit.wire->name)) {
				const RTLIL::SigSpec &actual = cell->getPort(port_bit.wire->name);
				if (port_bit.offset < actual.size()) {
					connected = true;
					result = gtrace(uint32_t(inst.parent), pseq->net_of(actual[port_bit.offset]), mode);
				}
			}
			if (!connected) { // a pin left open
				result.roots = result.direct = {global_root(qualified(ci, bit_name(port_bit)), ci, r.bit)};
				result.has_direct_root = result.all_direct = true;
			}
		}
		ctx[ci].groots_busy.erase(key);
		return *(ctx[ci].groots[key] = shared(std::move(result)));
	}

	// A net of an instance, traced to the design's roots.
	// (a reference into the memo of the instance: it stays valid)
	const GTrace &gtrace(uint32_t ci, CombNode net, Trace mode)
	{
		static const GTrace nothing;
		if (net == none)
			return nothing;
		GTrace result;
		// Thousands of flip-flop bits share one clock net: trace it once.
		auto key = std::make_pair(net, int(mode));
		auto memo = ctx[ci].gtraces.find(key);
		if (memo != ctx[ci].gtraces.end())
			return *memo->second;
		const ModuleSeq::Traced &local = dc.instances_[ci].seq->trace(net, mode);
		result.through_logic = local.through_logic;
		result.through_loop = local.through_loop;
		result.logic_then_register = local.logic_then_register;
		result.all_direct = local.dividers.empty();
		std::vector<uint32_t> plain;
		// The sets searched here are those of finished traces, which are in
		// order.  What is collected is put in order once, at the end:
		// thousands of roots of one net lead to the same design roots, and
		// merging each sorted copy in as it came made this function hours on
		// Caliptra Subsystem.
		auto in = [](const std::vector<uint32_t> &set, uint32_t id) { return std::binary_search(set.begin(), set.end(), id); };
		std::unordered_set<uint32_t> seen_roots, seen_dividers, seen_direct;
		auto add_new = [](std::vector<uint32_t> &into, std::unordered_set<uint32_t> &seen, const std::vector<uint32_t> &from) {
			for (uint32_t id : from)
				if (seen.insert(id).second)
					into.push_back(id);
		};
		// (latched, plain) already recorded for a divider
		std::unordered_map<uint32_t, uint8_t> sides;
		auto take = [&](const GTrace &up, bool latched) {
			add_new(result.roots, seen_roots, up.roots);
			add_new(result.dividers, seen_dividers, up.dividers);
			result.through_logic = result.through_logic || up.through_logic;
			result.through_loop = result.through_loop || up.through_loop;
			result.logic_then_register = result.logic_then_register || up.logic_then_register;
			for (uint32_t id : up.dividers) {
				uint8_t bit = latched || in(up.held, id) ? 2 : 1;
				uint8_t &had = sides[id];
				if (had & bit)
					continue;
				had |= bit;
				(bit == 2 ? result.held : plain).push_back(id);
			}
		};
		for (uint32_t root : local.roots) {
			const GTrace &up = groot(ci, root, mode);
			take(up, in(local.latched_roots, root));
			bool direct = in(local.direct_roots, root);
			if (!up.all_direct || !direct)
				result.all_direct = false;
			if (direct) {
				result.has_direct_root = result.has_direct_root || up.has_direct_root;
				add_new(result.direct, seen_direct, up.direct);
			}
		}
		for (uint32_t divider : local.dividers) {
			const GTrace &up = groot(ci, divider, mode);
			take(up, in(local.held, divider));
		}
		for (auto set : {&result.roots, &result.dividers, &result.direct})
			std::sort(set->begin(), set->end());
		std::sort(plain.begin(), plain.end());
		std::sort(result.held.begin(), result.held.end());
		result.held.erase(std::unique(result.held.begin(), result.held.end()), result.held.end());
		result.held.erase(std::remove_if(result.held.begin(), result.held.end(),
						 [&](uint32_t id) { return std::binary_search(plain.begin(), plain.end(), id); }),
				  result.held.end());
		return *(ctx[ci].gtraces[key] = shared(std::move(result)));
	}

	// The roots that make the domain of a clock.  A root reached through a
	// register next to one reached without is not the clock: the register
	// computes an enable or a select of the clock (`clk & en_q`), and the
	// clock of that register is where the enable comes from, not what
	// clocks the flops (OpenTitan Earlgrey: the core clock, gated by an
	// enable that a timer in another clock contributes to, was a domain of
	// two clocks).  Only a clock with no such root is a register output, a
	// divided clock, and belongs to the clock that divides it.
	static const std::vector<uint32_t> &clock_roots(const GTrace &clock) { return clock.direct.empty() ? clock.roots : clock.direct; }

	// A clock with several roots is usually one clock and its enables
	// (`clk & en`).  If exactly one of its roots clocks something on its own,
	// that root is the domain; otherwise (a clock mux) the whole set is.
	// A reset with several roots is reset by any of them: the set is kept.
	DomainId domain_of(int which, std::vector<uint32_t> roots)
	{
		if (roots.empty())
			return kNoDomain;
		if (which == CLOCK && roots.size() > 1) {
			std::vector<uint32_t> clocks;
			for (uint32_t r : roots)
				if (clock_candidates.count(r))
					clocks.push_back(r);
			if (clocks.size() == 1)
				roots = clocks;
		}
		auto it = domain_ids[which].find(roots);
		if (it != domain_ids[which].end())
			return it->second;
		dc.domains_[which].push_back(DomainInfo{roots});
		return domain_ids[which][roots] = DomainId(dc.domains_[which].size() - 1);
	}

	DomainId clock_domain(uint32_t ci, CombNode clock) { return domain_of(CLOCK, clock_roots(gtrace(ci, clock, Trace::Clock))); }

	// The reset domain of a register: the roots of all its asynchronous
	// controls together.
	DomainId reset_domain(uint32_t ci, const ModuleSeq::Reg &reg)
	{
		std::vector<uint32_t> roots;
		for (CombNode control : reg.async)
			add_all(roots, gtrace(ci, control, Trace::Reset).roots);
		return domain_of(RESET, roots);
	}

	void assign_domains()
	{
		// First every clock's roots, to learn which roots are clocks on their
		// own; only then can a gated clock be attributed to one of them.
		for (uint32_t ci = 0; ci < ctx.size(); ci++) {
			const ModuleSeq *seq = dc.instances_[ci].seq;
			auto note = [&](CombNode clock) {
				const std::vector<uint32_t> &roots = clock_roots(gtrace(ci, clock, Trace::Clock));
				if (roots.size() == 1)
					clock_candidates.insert(roots[0]);
			};
			for (auto &reg : seq->regs())
				note(reg.clock);
			for (auto &it : seq->mem_write_clocks())
				for (CombNode clock : it.second)
					note(clock);
			for (auto &read : seq->mem_reads())
				note(read.clock);
		}
		std::set<std::tuple<const GTrace *, DomainId, bool>> names_taken;
		for (uint32_t ci = 0; ci < ctx.size(); ci++) {
			const ModuleSeq *seq = dc.instances_[ci].seq;
			ctx[ci].reg_domain[CLOCK].resize(seq->regs().size());
			ctx[ci].reg_domain[RESET].resize(seq->regs().size());
			for (size_t r = 0; r < seq->regs().size(); r++) {
				const ModuleSeq::Reg &reg = seq->regs()[r];
				dc.register_bits_++;
				const GTrace &clock = gtrace(ci, reg.clock, Trace::Clock);
				DomainId domain = domain_of(CLOCK, clock_roots(clock));
				ctx[ci].reg_domain[CLOCK][r] = domain;
				if (domain == kNoDomain) {
					dc.unknown_clock_bits_++;
				} else {
					DomainInfo &info = dc.domains_[CLOCK][domain];
					info.bits++;
					// A clock that reaches its root without going through
					// a register is that clock, gated: the registers on
					// the way only compute the enable (a latch-based
					// clock gate, a clock mux).  With no such path the
					// clock is a register output: a divided clock.
					bool gated = clock.has_direct_root && clock.through_logic;
					if (gated)
						info.gated_bits++;
					else if (!clock.dividers.empty())
						info.divided_bits++;
					else if (clock.through_logic)
						info.gated_bits++;
					if (clock.through_loop)
						info.loop_bits++;
					// The registers of a bank share the trace of their clock:
					// its names are taken once per domain, not once per bit.
					if (names_taken.insert(std::make_tuple(&clock, domain, gated)).second)
						for (uint32_t divider : clock.dividers)
							(gated || std::binary_search(clock.held.begin(), clock.held.end(), divider) ? info.enables : info.dividers)
								.insert(dc.root_names_[divider]);
				}
				DomainId rdomain = reset_domain(ci, reg);
				ctx[ci].reg_domain[RESET][r] = rdomain;
				if (rdomain == kNoDomain) {
					dc.no_async_reset_bits_++;
				} else {
					DomainInfo &info = dc.domains_[RESET][rdomain];
					info.bits++;
					bool high = false, low = false;
					for (size_t k = 0; k < reg.async.size() && k < reg.async_high.size(); k++)
						if (reg.async[k] != none)
							(reg.async_high[k] ? high : low) = true;
					info.high_bits += high;
					info.low_bits += low;
				}
				if (reg.sync_reset != none) {
					// Named by its root when it is that root, gated or not;
					// a signal computed from registers (`if (start) cnt <= 0`)
					// is a clear of its own, named where it is.
					const GTrace &sync = gtrace(ci, reg.sync_reset, Trace::Reset);
					const std::vector<uint32_t> &roots = sync.roots;
					std::string name;
					for (uint32_t root : roots)
						name += (name.empty() ? "" : ", ") + dc.root_names_[root];
					bool local = roots.empty() || !sync.all_direct;
					if (local) {
						RTLIL::SigBit best;
						for (BitId bit : seq->graph().net_bits(NetId(reg.sync_reset))) {
							RTLIL::SigBit sig = seq->graph().sigbit(bit);
							if (best.wire == nullptr || (sig.wire->name.isPublic() && !best.wire->name.isPublic()))
								best = sig;
						}
						name = qualified(ci, bit_name(best));
					} else if (roots.size() != 1) {
						name = "{" + name + "}";
					}
					auto found = sync_reset_ids.find(name);
					if (found == sync_reset_ids.end()) {
						found = sync_reset_ids.emplace(name, dc.sync_resets_.size()).first;
						dc.sync_resets_.push_back(DesignCdc::SyncResetInfo{name});
						dc.sync_resets_.back().local = local;
					}
					DesignCdc::SyncResetInfo &info = dc.sync_resets_[found->second];
					info.bits++;
					(reg.sync_high ? info.high_bits : info.low_bits)++;
					if (rdomain != kNoDomain)
						info.also_async_bits++;
				} else if (rdomain == kNoDomain) {
					dc.no_reset_bits_++;
				}
			}
			for (auto &it : seq->mem_write_clocks())
				for (CombNode clock : it.second) {
					DomainId domain = clock_domain(ci, clock);
					if (domain != kNoDomain)
						dc.domains_[CLOCK][domain].memories++;
				}
		}
	}

	// A signal launched in domain `d` is foreign to a register of domain
	// `to` when the clocks differ; for resets, when some reset of `d` does
	// not also reset the register.
	bool is_foreign(int which, DomainId d, DomainId to) const
	{
		if (which == CLOCK)
			return d != to;
		// A flop with no asynchronous reset is in no reset domain.  It is at
		// risk only from a PARTIAL reset: one that can fire while flops
		// under another reset keep running.  When the launching reset also
		// resets every other resettable flop of the design (a design with
		// one reset is the common case), nothing downstream is running.
		if (to == kNoDomain)
			return all_unreset || partial_reset[d];
		const std::vector<uint32_t> &from = dc.domains_[RESET][d].roots, &dest = dc.domains_[RESET][to].roots;
		return !std::includes(dest.begin(), dest.end(), from.begin(), from.end());
	}

	// ------------------------------------------------------ launch domains
	uint32_t set_id(std::vector<DomainId> set)
	{
		auto it = set_ids.find(set);
		if (it != set_ids.end())
			return it->second;
		sets.push_back(set);
		return set_ids[set] = uint32_t(sets.size() - 1);
	}

	uint32_t set_union(uint32_t a, uint32_t b)
	{
		if (a == b || b == 0)
			return a;
		if (a == 0)
			return b;
		uint64_t key = (uint64_t(std::min(a, b)) << 32) | std::max(a, b);
		auto it = union_memo.find(key);
		if (it != union_memo.end())
			return it->second;
		std::vector<DomainId> merged;
		std::set_union(sets[a].begin(), sets[a].end(), sets[b].begin(), sets[b].end(), std::back_inserter(merged));
		return union_memo[key] = set_id(merged);
	}

	using Launch = ElabLaunch;

	// The storage of an asynchronous FIFO is written in one clock and read
	// in another with no synchronizer: the read side takes a word only when
	// its copy of the write pointer says the word was written, some cycles
	// ago.  What it reads does not move, and it is data of the read clock.
	//
	// A FIFO is known by its pointers: in one module, a register of each of
	// two clocks that holds a Gray code (or is one bit) and goes, as it is,
	// into a synchronizer of the other clock.  Its storage is
	//  * a memory written in one of the two clocks and read, with no clock,
	//    at an address held by registers of the other, or
	//  * a register of one of the two clocks that loads under a condition
	//    the pointer of that clock also loads under (the write strobe) and
	//    that nothing of its own clock reads: the one word of a FIFO of
	//    depth 1, the data of a request / acknowledge handshake.
	// -all keeps them the crossings they structurally are.
	struct FifoSide {
		DomainId from, to;
		uint32_t reg;
	};
	struct Fifo {
		bool known = false;
		std::vector<FifoSide> pointers;
		std::map<uint32_t, DomainId> storage; // register -> the clock that reads it
		std::map<RTLIL::Cell *, bool> reads;
	};
	std::map<uint32_t, Fifo> fifos;
	std::map<const ModuleSeq *, std::vector<uint32_t>> gray_of_module;

	// True when `node` is computed from the nets of `from` and nothing else
	// (the test of an asynchronous reset).
	bool computed_only_from(const CombGraph &cg, CombNode node, const std::vector<CombNode> &from, int depth = 0) const
	{
		if (std::find(from.begin(), from.end(), node) != from.end())
			return true;
		if (depth > 8 || cg.in(node).empty())
			return false;
		for (auto &arc : cg.in(node))
			if (!computed_only_from(cg, arc.to, from, depth + 1))
				return false;
		return true;
	}

	// What decides that a register loads, its asynchronous reset aside.
	std::vector<CombNode> write_strobes(const ModuleSeq *seq, const ModuleSeq::Reg &reg, bool &holds) const
	{
		std::vector<CombNode> strobes;
		const CombGraph &cg = seq->comb();
		// The node of an `if` or a `case` (a nested one depends on the
		// ones around it): the signals it tests.
		std::vector<CombNode> todo = load_conditions(seq, reg, {}, holds);
		std::set<CombNode> seen(todo.begin(), todo.end());
		while (!todo.empty() && seen.size() < 256) {
			CombNode n = todo.back();
			todo.pop_back();
			if (computed_only_from(cg, n, reg.async))
				continue;
			if (cg.is_net(n)) {
				strobes.push_back(n);
				continue;
			}
			for (auto &arc : cg.in(n))
				if (!arc.async && seen.insert(arc.to).second)
					todo.push_back(arc.to);
		}
		std::sort(strobes.begin(), strobes.end());
		return strobes;
	}

	// True when nothing of the clock of register `r` reads it, itself
	// aside: the storage of a FIFO is read by the other side only.
	bool read_by_other_clocks_only(uint32_t ci, uint32_t r)
	{
		const ModuleSeq *seq = dc.instances_[ci].seq;
		const ModuleGraph &g = seq->graph();
		const CombGraph &cg = seq->comb();
		DomainId own = ctx[ci].reg_domain[CLOCK][r];
		RTLIL::Wire *wire = g.sigbit(seq->regs()[r].q).wire;
		std::set<CombNode> seen{CombNode(g.net(seq->regs()[r].q))};
		std::vector<CombNode> todo(seen.begin(), seen.end());
		while (!todo.empty()) {
			CombNode n = todo.back();
			todo.pop_back();
			for (auto &arc : cg.out(n))
				if (!arc.async && seen.insert(arc.to).second)
					todo.push_back(arc.to);
			if (seen.size() > 4096)
				return false;
		}
		for (uint32_t o = 0; o < seq->regs().size(); o++) {
			const ModuleSeq::Reg &other = seq->regs()[o];
			if (ctx[ci].reg_domain[CLOCK][o] != own || g.sigbit(other.q).wire == wire)
				continue;
			if (other.d != none && seen.count(other.d))
				return false;
			for (CombNode control : other.controls)
				if (control != none && seen.count(control))
					return false;
		}
		return true;
	}

	// The clocks of the registers that capture `net` of instance `ci` as it
	// is: through wires, the reset or hold of the capturing flop, and the
	// ports of the instances below (a synchronizer is often a module, and
	// its flops modules again).
	std::map<const ModuleSeq *, std::multimap<CombNode, uint32_t>> regs_by_d;
	void captured_as_is(uint32_t ci, CombNode net, std::set<DomainId> &into, int depth)
	{
		const ModuleSeq *seq = dc.instances_[ci].seq;
		const ModuleGraph &g = seq->graph();
		const CombGraph &cg = seq->comb();
		auto by_d = regs_by_d.find(seq);
		if (by_d == regs_by_d.end()) {
			by_d = regs_by_d.emplace(seq, std::multimap<CombNode, uint32_t>()).first;
			for (uint32_t r = 0; r < seq->regs().size(); r++)
				if (seq->regs()[r].d != none)
					by_d->second.emplace(seq->regs()[r].d, r);
		}
		std::vector<CombNode> todo{net};
		std::set<CombNode> seen{net};
		while (!todo.empty() && seen.size() < 256) {
			CombNode n = todo.back();
			todo.pop_back();
			auto range = by_d->second.equal_range(n);
			for (auto it = range.first; it != range.second; ++it)
				if (ctx[ci].reg_domain[CLOCK][it->second] != kNoDomain)
					into.insert(ctx[ci].reg_domain[CLOCK][it->second]);
			if (cg.is_net(n) && depth < 4)
				for (BitId name : g.net_bits(NetId(n)))
					for (auto &pin : g.readers(name)) {
						const auto &node = g.node(pin.node);
						if (node.kind != NodeKind::Cell)
							continue;
						int child = child_of(ci, node.cell);
						if (child < 0)
							continue;
						const ModuleGraph &cgraph = dc.instances_[child].seq->graph();
						if (dc.instances_[child].trusted) {
							std::set<DomainId> out;
							for (auto &seed : ctx[child].out_seed[CLOCK])
								for (DomainId d : sets[seed.second.first])
									out.insert(d);
							if (out.size() == 1)
								into.insert(*out.begin());
							continue;
						}
						RTLIL::Wire *port = cgraph.module()->wire(pin.port);
						if (port != nullptr && port->port_input && pin.offset < port->width)
							captured_as_is(uint32_t(child), CombNode(cgraph.net(cgraph.wire_base(port) + pin.offset)), into, depth + 1);
					}
			for (auto &arc : cg.out(n))
				if (arc.copy && !arc.async && seen.insert(arc.to).second)
					todo.push_back(arc.to);
		}
	}

	Fifo &fifo_of(uint32_t ci)
	{
		Fifo &f = fifos[ci];
		if (f.known)
			return f;
		f.known = true;
		if (report_all)
			return f;
		const ModuleSeq *seq = dc.instances_[ci].seq;
		const ModuleGraph &g = seq->graph();
		// --- the pointers
		auto gray = gray_of_module.find(seq);
		if (gray == gray_of_module.end())
			gray = gray_of_module.emplace(seq, gray_registers(seq)).first;
		for (uint32_t r = 0; r < seq->regs().size(); r++) {
			DomainId from = ctx[ci].reg_domain[CLOCK][r];
			if (from == kNoDomain)
				continue;
			if (g.sigbit(seq->regs()[r].q).wire->width != 1 && std::find(gray->second.begin(), gray->second.end(), r) == gray->second.end())
				continue;
			std::set<DomainId> into;
			captured_as_is(ci, CombNode(g.net(seq->regs()[r].q)), into, 0);
			for (DomainId to : into)
				if (to != from)
					f.pointers.push_back({from, to, r});
		}
		// --- the storage in registers
		for (auto &p : f.pointers) {
			bool back = false, holds = false;
			for (auto &q : f.pointers)
				back = back || (q.from == p.to && q.to == p.from);
			if (!back)
				continue;
			std::vector<CombNode> strobes = write_strobes(seq, seq->regs()[p.reg], holds);
			if (!holds || strobes.empty())
				continue;
			for (uint32_t r = 0; r < seq->regs().size(); r++) {
				if (ctx[ci].reg_domain[CLOCK][r] != p.from || r == p.reg)
					continue;
				bool is_pointer = false;
				for (auto &q : f.pointers)
					is_pointer = is_pointer || q.reg == r;
				if (is_pointer)
					continue;
				bool keeps = false, shared = false;
				for (CombNode n : write_strobes(seq, seq->regs()[r], keeps))
					shared = shared || std::binary_search(strobes.begin(), strobes.end(), n);
				if (!keeps || !shared || !read_by_other_clocks_only(ci, r))
					continue;
				auto slot = f.storage.emplace(r, p.to);
				if (!slot.second && slot.first->second != p.to)
					slot.first->second = kNoDomain; // two read clocks: not known
			}
		}
		for (auto it = f.storage.begin(); it != f.storage.end();)
			it = it->second == kNoDomain ? f.storage.erase(it) : std::next(it);
		return f;
	}

	bool fifo_read(uint32_t ci, const ModuleSeq::MemRead &read)
	{
		Fifo &f = fifo_of(ci);
		if (f.pointers.empty())
			return false;
		auto known = f.reads.find(read.cell);
		if (known != f.reads.end())
			return known->second;
		const ModuleSeq *seq = dc.instances_[ci].seq;
		auto decide = [&]() {
			DomainId write = kNoDomain, address = kNoDomain;
			auto writers = seq->mem_write_clocks().find(read.memid);
			if (writers == seq->mem_write_clocks().end() || writers->second.empty())
				return false;
			for (CombNode clock : writers->second) {
				DomainId d = clock_domain(ci, clock);
				if (d == kNoDomain || (write != kNoDomain && d != write))
					return false;
				write = d;
			}
			for (auto bit : read.cell->getPort(ID::ADDR)) {
				if (bit.wire == nullptr)
					continue;
				const std::vector<uint32_t> *regs = seq->regs_driving(seq->net_of(bit));
				if (regs == nullptr || regs->empty())
					return false;
				for (uint32_t r : *regs) {
					DomainId d = ctx[ci].reg_domain[CLOCK][r];
					if (d == kNoDomain || (address != kNoDomain && d != address))
						return false;
					address = d;
				}
			}
			if (address == kNoDomain || address == write)
				return false;
			bool forth = false, back = false;
			for (auto &p : f.pointers) {
				forth = forth || (p.from == write && p.to == address);
				back = back || (p.from == address && p.to == write);
			}
			return forth && back;
		};
		return f.reads[read.cell] = decide();
	}

	// The launch domains of every node of one instance, for clocks or for
	// resets.  Without `with_inputs` only what is launched inside the
	// instance and below it is counted: that is what the instance
	// contributes to its outputs.
	// `clocks`, for the reset domains: what the clocks of this instance launch.
	Launch propagate(uint32_t ci, int which, bool with_inputs, const Launch *clocks = nullptr)
	{
		const ModuleSeq *seq = dc.instances_[ci].seq;
		const ModuleGraph &g = seq->graph();
		const CombGraph &cg = seq->comb();
		Launch l;
		l.set.assign(cg.num_nodes(), 0);
		l.point.assign(cg.num_nodes(), false);
		std::vector<CombNode> work;
		auto seed = [&](CombNode node, uint32_t set, bool point) {
			if (node == none || set == 0)
				return;
			if (point)
				l.point[node] = true;
			uint32_t merged = set_union(l.set[node], set);
			if (merged != l.set[node]) {
				l.set[node] = merged;
				work.push_back(node);
			}
		};
		auto seed_domain = [&](CombNode node, DomainId domain) {
			if (domain != kNoDomain)
				seed(node, set_id({domain}), true);
		};

		if (which == TAG)
			for (auto &tag : ctx[ci].tag_seeds)
				seed(tag.first, set_id({tag.second}), true);
		else
			for (size_t r = 0; r < seq->regs().size(); r++)
			{
				DomainId domain = ctx[ci].reg_domain[which][r];
				if (which == CLOCK && domain != kNoDomain) {
					const Fifo &f = fifo_of(ci);
					auto stored = f.storage.find(uint32_t(r));
					if (stored != f.storage.end())
						domain = stored->second;
				}
				seed_domain(CombNode(g.net(seq->regs()[r].q)), domain);
			}

		// What a memory read port returns was stored by the write clock(s);
		// a clocked port registers it in the read clock.  Memories have no
		// reset.
		if (which == CLOCK)
			for (auto &read : seq->mem_reads()) {
				std::string label = "memory " + (read.memid.rfind("\\", 0) == 0 ? read.memid.substr(1) : read.memid);
				for (auto bit : read.cell->getPort(ID::DATA)) {
					CombNode net = seq->net_of(bit);
					if (net == none)
						continue;
					// The memory is the source of what its write clocks
					// launch, not of what the address brings along.
					auto from = [&](CombNode clock) {
						DomainId domain = clock_domain(ci, clock);
						if (domain == kNoDomain)
							return;
						l.label[net].push_back({domain, label});
						seed_domain(net, domain);
					};
					if (read.clock != none) {
						from(read.clock);
						continue;
					}
					if (fifo_read(ci, read))
						continue;
					auto writers = seq->mem_write_clocks().find(read.memid);
					if (writers != seq->mem_write_clocks().end())
						for (CombNode clock : writers->second)
							from(clock);
				}
			}

		// Outputs of the instances below, and inputs from the instance above.
		for (uint32_t i = 0; i < seq->insts().size(); i++) {
			int child = ctx[ci].children[i];
			if (child < 0)
				continue;
			const ModuleSeq::Inst &inst = seq->insts()[i];
			const ModuleGraph &cgraph = inst.child->graph();
			for (auto &conn : inst.cell->connections()) {
				RTLIL::Wire *port = cgraph.module()->wire(conn.first);
				if (port == nullptr || !port->port_output)
					continue;
				BitId base = cgraph.wire_base(port);
				for (int k = 0; k < conn.second.size() && k < port->width; k++) {
					auto it = ctx[child].out_seed[which].find(base + k);
					if (it == ctx[child].out_seed[which].end())
						continue;
					CombNode net = seq->net_of(conn.second[k]);
					seed(net, it->second.first, it->second.second);
					auto label = ctx[child].out_label[which].find(base + k);
					if (net != none && label != ctx[child].out_label[which].end())
						l.label[net] = label->second;
				}
			}
		}
		if (with_inputs)
			for (auto &it : ctx[ci].in_seed[which]) {
				seed(CombNode(g.net(it.first)), it.second.first, it.second.second);
				auto label = ctx[ci].in_label[which].find(it.first);
				if (label != ctx[ci].in_label[which].end())
					l.label[CombNode(g.net(it.first))] = label->second;
			}

		auto drain = [&]() {
			while (!work.empty()) {
				CombNode n = work.back();
				work.pop_back();
				for (auto &arc : cg.out(n)) {
					// The asynchronous reset of a register is not data it
					// captures: what clocks the reset does not come out of the
					// register with its value.  (`rstsync` checks resets.)
					if (arc.async)
						continue;
					uint32_t merged = set_union(l.set[arc.to], l.set[n]);
					if (merged != l.set[arc.to]) {
						l.set[arc.to] = merged;
						work.push_back(arc.to);
					}
				}
			}
		};
		drain();
		// A register with no asynchronous reset is in no reset domain: it
		// is data (the storage of a FIFO, a pipeline stage), and what it
		// holds is as good as what it captured.  It passes the reset domains
		// of what it captures on to whoever reads it, and is not itself the
		// end of a crossing.
		if (which == RESET)
			for (bool changed = true; changed;) {
				changed = false;
				for (size_t r = 0; r < seq->regs().size(); r++) {
					const ModuleSeq::Reg &reg = seq->regs()[r];
					if (ctx[ci].reg_domain[RESET][r] != kNoDomain || ctx[ci].reg_domain[CLOCK][r] == kNoDomain)
						continue;
					// ... unless what it captures comes from another clock:
					// it is then the first flop of a clock synchronizer
					// (or a crossing `cdc` reports).  What settles there
					// settles whatever made the signal change, a reset
					// included, so the reset domain ends with it.
					if (clocks != nullptr && reg.d != none && carries_foreign(*clocks, CLOCK, reg.d, ctx[ci].reg_domain[CLOCK][r]))
						continue;
					uint32_t in = reg.d != none ? l.set[reg.d] : 0;
					for (CombNode control : reg.controls)
						if (control != none)
							in = set_union(in, l.set[control]);
					CombNode q = CombNode(g.net(reg.q));
					if (in == 0 || set_union(l.set[q], in) == l.set[q])
						continue;
					seed(q, in, true);
					changed = true;
				}
				drain();
			}
		return l;
	}

	// True when the value on `start` is an untouched copy of a launching
	// register's output: nothing but wires (and module ports) in between.
	bool is_pure(const ModuleSeq *seq, const Launch &l, CombNode start) const
	{
		const CombGraph &cg = seq->comb();
		CombNode cur = start;
		for (int steps = 0; steps < 256; steps++) {
			if (l.point[cur])
				return true;
			CombNode next = none;
			int copies = 0;
			for (auto &arc : cg.in(cur)) {
				if (!arc.copy)
					return false;
				copies++;
				next = arc.to;
			}
			if (copies != 1)
				return false;
			cur = next;
		}
		return false;
	}

	// What the instance contributes to its outputs, for the instance above.
	Launch summarize_outputs(uint32_t ci, int which, const Launch *clocks = nullptr)
	{
		const ModuleSeq *seq = dc.instances_[ci].seq;
		const ModuleGraph &g = seq->graph();
		Launch l = propagate(ci, which, false, clocks);
		for (auto wire : g.wires()) {
			if (!wire->port_output)
				continue;
			for (int k = 0; k < wire->width; k++) {
				BitId bit = g.wire_base(wire) + k;
				CombNode net = CombNode(g.net(bit));
				if (l.set[net] == 0)
					continue;
				ctx[ci].out_seed[which][bit] = {l.set[net], is_pure(seq, l, net)};
				if (which != TAG)
					ctx[ci].out_label[which][bit] = labels_of(ci, l, net);
			}
		}
		return l;
	}

	// A source name found inside an instance, as it reads from anywhere in
	// the design: `u_a.q`, `memory u_a.mem`.  A name that already came from
	// another instance is left as it is.
	std::string design_name(uint32_t ci, const std::pair<std::string, bool> &source) const
	{
		if (source.first.empty() || source.second)
			return source.first;
		std::string name = source.first.rfind("memory ", 0) == 0 ? "memory " + qualified(ci, source.first.substr(7))
									    : qualified(ci, source.first);
		// The name leaves the instance here: keep where it is declared,
		// for the instance that reports a crossing from it.
		std::string src = local_src(ci, source.first);
		if (!src.empty())
			design_src_.emplace(name, src);
		return name;
	}

	// Where the register or memory `name` of instance `ci` is declared
	// (`a.sv:12.9-12.12`); empty when the netlist does not say.
	std::string local_src(uint32_t ci, const std::string &name) const
	{
		RTLIL::Module *module = dc.instances_[ci].seq->graph().module();
		std::string src;
		if (name.rfind("memory ", 0) == 0) {
			std::string memid = name.substr(7);
			for (auto &it : module->memories)
				if (it.second->name.unescape() == memid)
					src = it.second->get_src_attribute();
			if (src.empty())
				for (auto cell : module->cells())
					if (cell->type.in(ID($mem), ID($mem_v2)) && cell->hasParam(ID::MEMID)) {
						std::string id = cell->getParam(ID::MEMID).decode_string();
						if (id == memid || id == "\\" + memid)
							src = cell->get_src_attribute();
					}
		} else if (RTLIL::Wire *wire = module->wire(name[0] == '$' ? name : "\\" + name)) {
			src = wire->get_src_attribute();
		}
		return src.substr(0, src.find('|'));
	}

	// Where the source of a crossing found in instance `ci` is declared.
	std::string source_src(uint32_t ci, const std::pair<std::string, bool> &source) const
	{
		if (source.first.empty())
			return "";
		if (!source.second)
			return local_src(ci, source.first);
		auto it = design_src_.find(source.first);
		return it == design_src_.end() ? std::string() : it->second;
	}
	mutable std::unordered_map<std::string, std::string> design_src_; // design name of a source -> where it is declared

	// ----------------------------------------------------------- crossings
	bool carries_foreign(const Launch &l, int which, CombNode node, DomainId to) const
	{
		for (DomainId d : sets[l.set[node]])
			if (is_foreign(which, d, to))
				return true;
		return false;
	}

	std::vector<DomainId> foreign_domains(const Launch &l, int which, CombNode node, DomainId to) const
	{
		std::vector<DomainId> result;
		for (DomainId d : sets[l.set[node]])
			if (is_foreign(which, d, to))
				result.push_back(d);
		return result;
	}

	// Walk back from what a register captures, as long as the value arrives
	// unchanged from exactly one place.  True when the walk ends on a
	// launching register's output with nothing but wires in between.
	bool direct_source(const ModuleSeq *seq, const Launch &l, int which, CombNode start, CombNode own_q, DomainId to, CombNode &source,
			   std::string &why, const std::vector<CombNode> &skip = {}) const
	{
		const CombGraph &cg = seq->comb();
		CombNode cur = start;
		for (int steps = 0; steps < 256; steps++) {
			if (l.point[cur] && carries_foreign(l, which, cur, to)) {
				source = cur;
				return true;
			}
			CombNode next = none;
			int copies = 0;
			for (auto &arc : cg.in(cur)) {
				if (arc.to == own_q && arc.copy)
					continue; // the register keeping its own value
				if (std::find(skip.begin(), skip.end(), arc.to) != skip.end())
					continue; // the test of its asynchronous reset
				if (!arc.copy) {
					if (cg.is_net(arc.to) || carries_foreign(l, which, arc.to, to)) {
						why = cg.is_net(arc.to) ? "it goes through combinational logic first" : "it is used as a condition";
						return false;
					}
					continue; // a condition that does not involve the crossing signal
				}
				copies++;
				next = arc.to;
			}
			if (copies != 1) {
				why = copies == 0 ? "it goes through combinational logic first" : "it is selected among several sources";
				return false;
			}
			cur = next;
		}
		why = "it goes through combinational logic first";
		return false;
	}

	// Which of a module's instances a cell is (the index `children` uses).
	mutable std::unordered_map<const ModuleSeq *, std::unordered_map<const RTLIL::Cell *, uint32_t>> inst_index_;
	int child_of(uint32_t ci, const RTLIL::Cell *cell) const
	{
		const ModuleSeq *seq = dc.instances_[ci].seq;
		auto found = inst_index_.find(seq);
		if (found == inst_index_.end()) {
			found = inst_index_.emplace(seq, std::unordered_map<const RTLIL::Cell *, uint32_t>()).first;
			for (uint32_t i = 0; i < seq->insts().size(); i++)
				found->second[seq->insts()[i].cell] = i;
		}
		auto it = found->second.find(cell);
		return it == found->second.end() ? -1 : ctx[ci].children[it->second];
	}

	// A register of the design: the instance, and its index there.
	using RegRef = std::pair<uint32_t, uint32_t>;

	// The output of a first synchronizer stage must feed a second flop of the
	// same domain and nothing else.  The second flop may be anywhere the
	// wire goes: up through an output port, down into an instance (a
	// synchronizer made of two instances of a flop module, one per stage).
	// `stages`, when given, receives the flops found.
	bool has_second_stage(uint32_t ci, int which, uint32_t reg_index, std::string &why, std::vector<RegRef> *stages = nullptr) const
	{
		const DomainId clock = ctx[ci].reg_domain[CLOCK][reg_index], reset = ctx[ci].reg_domain[RESET][reg_index];
		const ModuleSeq *first = dc.instances_[ci].seq;
		std::set<std::pair<uint32_t, CombNode>> seen;
		std::vector<std::pair<uint32_t, CombNode>> stack;
		auto visit = [&](uint32_t where, CombNode node) {
			if (node != none && seen.insert({where, node}).second)
				stack.push_back({where, node});
		};
		visit(ci, CombNode(first->graph().net(first->regs()[reg_index].q)));
		bool found = false;
		while (!stack.empty()) {
			uint32_t at = stack.back().first;
			CombNode n = stack.back().second;
			stack.pop_back();
			const Instance &inst = dc.instances_[at];
			const ModuleSeq *seq = inst.seq;
			const ModuleGraph &g = seq->graph();
			const CombGraph &cg = seq->comb();
			if (const std::vector<uint32_t> *captures = seq->regs_capturing(n))
				for (uint32_t other : *captures) {
					if (at == ci && other == reg_index)
						continue;
					// The next stage must be in the same clock AND the same
					// reset domain as this one.
					if (ctx[at].reg_domain[CLOCK][other] != clock) {
						why = "its output is captured in another clock domain";
						return false;
					}
					if (which == RESET && ctx[at].reg_domain[RESET][other] != reset) {
						why = "its output is captured in another reset domain";
						return false;
					}
					if (seq->regs()[other].d != n) {
						why = "its output is used as an enable or reset";
						return false;
					}
					found = true;
					if (stages != nullptr)
						stages->push_back({at, other});
				}
			for (BitId bit : g.net_bits(NetId(n)))
				for (auto &pin : g.readers(bit)) {
					const Node &node = g.node(pin.node);
					if (node.kind == NodeKind::ModulePort) {
						// Out of the instance: on with whatever the
						// instance above connects to the port.
						RTLIL::SigBit port_bit = g.sigbit(bit);
						RTLIL::Cell *cell = inst.parent < 0 ? nullptr : dc.instances_[inst.parent].seq->insts()[inst.inst].cell;
						if (cell == nullptr) {
							why = "its output leaves the module";
							return false;
						}
						if (!cell->hasPort(port_bit.wire->name) || port_bit.offset >= cell->getPort(port_bit.wire->name).size())
							continue; // a pin left open
						visit(uint32_t(inst.parent),
						      dc.instances_[inst.parent].seq->net_of(cell->getPort(port_bit.wire->name)[port_bit.offset]));
						continue;
					}
					if (node.kind == NodeKind::Cell && !node.cell->is_builtin_ff()) {
						if (g.module()->design->module(node.cell->type) == nullptr) {
							why = "its output is used by logic";
							return false;
						}
						// Into an instance: on with the port inside it.  A
						// synchronizer module is a second stage by itself.
						int child = child_of(at, node.cell);
						if (child < 0) {
							why = "its output enters an instance";
							return false;
						}
						if (dc.instances_[child].trusted) {
							found = true;
							continue;
						}
						const ModuleGraph &cgraph = dc.instances_[child].seq->graph();
						RTLIL::Wire *port = cgraph.module()->wire(pin.port);
						if (port == nullptr || pin.offset >= port->width)
							continue;
						visit(uint32_t(child), CombNode(cgraph.net(cgraph.wire_base(port) + pin.offset)));
						continue;
					}
					if (pin.role == PinRole::ProcSync || pin.role == PinRole::ProcMemWrite) {
						why = "its output is used as a clock or by a memory write";
						return false;
					}
				}
			for (auto &arc : cg.out(n)) {
				// What an instance does with the wire was looked at inside
				// it; the reset of a flop is not a use of its data.
				if (arc.async)
					continue;
				if (!arc.copy) {
					why = "its output is used by logic";
					return false;
				}
				visit(at, arc.to);
			}
		}
		if (!found)
			why = "there is no second flop after it";
		return found;
	}

	// The last flop of the synchronizer that starts at register `first` of
	// instance `ci`: follow the flops that capture one another directly.
	RegRef sync_chain_end(uint32_t ci, uint32_t first) const
	{
		RegRef cur = {ci, first};
		for (int stage = 0; stage < 8; stage++) {
			std::string why;
			std::vector<RegRef> next;
			if (!has_second_stage(cur.first, CLOCK, cur.second, why, &next) || next.empty())
				break;
			cur = next[0];
		}
		return cur;
	}

	// A launching register or memory that reaches `start`, for the report,
	// and whether the name is already a design-level one (it came from
	// another instance).  `wanted` says which launch domains the caller is
	// after: the walk only follows nodes that carry one, and a name another
	// instance gave is taken only when it is the name of such a domain.
	template <typename Wanted>
	std::pair<std::string, bool> find_source_if(const ModuleSeq *seq, const Launch &l, CombNode start, Wanted wanted,
						    const std::vector<CombNode> &skip = {}) const
	{
		const ModuleGraph &g = seq->graph();
		const CombGraph &cg = seq->comb();
		auto carries = [&](CombNode node) {
			for (DomainId d : sets[l.set[node]])
				if (wanted(d))
					return true;
			return false;
		};
		std::set<CombNode> seen = {start};
		seen.insert(skip.begin(), skip.end());
		std::vector<CombNode> stack = {start};
		while (!stack.empty()) {
			CombNode n = stack.back();
			stack.pop_back();
			// A launch point, or a net another instance already named the
			// source of (its value went through logic on the way).
			if (cg.is_net(n) && carries(n)) {
				auto labels = l.label.find(n);
				if (labels != l.label.end()) {
					for (auto &label : labels->second)
						if (wanted(label.first))
							return {label.second, label.second.rfind("memory ", 0) != 0 || is_port_net(g, n)};
				} else if (l.point[n]) {
					RTLIL::SigBit best;
					for (BitId bit : g.net_bits(NetId(n))) {
						RTLIL::SigBit sig = g.sigbit(bit);
						if (best.wire == nullptr || (sig.wire->name.isPublic() && !best.wire->name.isPublic()))
							best = sig;
					}
					return {best.wire->name.unescape(), false};
				}
			}
			for (auto &arc : cg.in(n))
				if (!arc.async && carries(arc.to) && seen.insert(arc.to).second)
					stack.push_back(arc.to);
		}
		return {"", false};
	}

	// ... for a signal foreign to domain `to` (every domain is foreign to
	// kNoDomain).
	std::pair<std::string, bool> find_source(const ModuleSeq *seq, const Launch &l, int which, CombNode start, DomainId to,
						 const std::vector<CombNode> &skip = {}) const
	{
		return find_source_if(seq, l, start, [&](DomainId d) { return is_foreign(which, d, to); }, skip);
	}

	// What decides that a register loads: the conditions of the `if`s and
	// `case`s its next value is written under (nested ones are helper nodes
	// of the graph), and its enable pins.  `holds`: it keeps its value when
	// they do not let it load.
	std::vector<CombNode> load_conditions(const ModuleSeq *seq, const ModuleSeq::Reg &reg, const std::vector<CombNode> &skip, bool &holds) const
	{
		const CombGraph &cg = seq->comb();
		CombNode own = CombNode(seq->graph().net(reg.q));
		std::vector<CombNode> conditions, todo = {reg.d};
		std::set<CombNode> seen = {reg.d};
		holds = false;
		while (!todo.empty() && seen.size() < 4096) {
			CombNode n = todo.back();
			todo.pop_back();
			for (auto &arc : cg.in(n)) {
				if (arc.copy && !arc.async && arc.to == own)
					holds = true;
				if (arc.async || std::find(skip.begin(), skip.end(), arc.to) != skip.end())
					continue;
				if (!arc.copy)
					conditions.push_back(arc.to);
				else if (arc.to == own)
					;
				else if (!cg.is_net(arc.to) && seen.insert(arc.to).second)
					todo.push_back(arc.to);
			}
		}
		for (size_t i = 0; i < reg.controls.size(); i++)
			if (reg.controls[i] != none) {
				conditions.push_back(reg.controls[i]);
				// an enable holds; a synchronous reset gives a value
				holds = holds || i < reg.enables;
			}
		return conditions;
	}

	// In a process, the next value of a register with an asynchronous reset
	// is written under `if (rst) ... else ...`: the reset is a condition of
	// what the register captures.  It is not data (`rstsync` is the rule
	// about where a reset comes from), so those conditions are set aside:
	// the nodes that feed the captured value and are computed from nothing
	// but the asynchronous controls of the register.
	std::vector<CombNode> reset_tests(uint32_t ci, const ModuleSeq *seq, const Launch &l, const ModuleSeq::Reg &reg, DomainId to) const
	{
		std::vector<CombNode> tests;
		if (reg.d == none || reg.async.empty())
			return tests;
		const CombGraph &cg = seq->comb();
		// An asynchronous arc ends at the output of a register: what its
		// reset does to it.  When that register is in the clock of the one
		// that captures, its output brings nothing foreign but its reset,
		// and stays with the reset tests.  The output of a register of
		// ANOTHER clock is data that crosses, whatever its reset: setting it
		// aside hid every crossing between two registers with one reset.
		auto same_clock_register = [&](CombNode q) {
			const std::vector<uint32_t> *regs = seq->regs_driving(q);
			if (regs != nullptr && !regs->empty()) {
				for (uint32_t r : *regs)
					if (ctx[ci].reg_domain[CLOCK][r] != to)
						return false;
				return true;
			}
			// An output of an instance below (a synchronizer module with
			// the same reset): its registers are not seen from here.  What
			// it carries besides what its reset brings is its own clock.
			std::set<DomainId> from_reset;
			for (auto &in : cg.in(q))
				if (in.async)
					for (DomainId d : sets[l.set[in.to]])
						from_reset.insert(d);
			for (DomainId d : sets[l.set[q]])
				if (d != to && !from_reset.count(d))
					return false;
			return true;
		};
		// A control, or something computed from the controls alone
		// (`!rst_n`, `rst_a | rst_b`): a few levels, no more.
		std::function<bool(CombNode, int)> only_controls = [&](CombNode n, int depth) {
			if (std::find(reg.async.begin(), reg.async.end(), n) != reg.async.end())
				return true;
			if (depth == 0 || cg.in(n).empty())
				return false;
			for (auto &in : cg.in(n))
				if ((in.async && !same_clock_register(n)) || !only_controls(in.to, depth - 1))
					return false;
			return true;
		};
		for (auto &arc : cg.in(reg.d))
			if ((!arc.async || same_clock_register(reg.d)) && only_controls(arc.to, 4))
				tests.push_back(arc.to);
		return tests;
	}

	// The launch domains foreign to `to` that reach the captured value of
	// a register, the tests of its asynchronous reset set aside.
	std::vector<DomainId> captured_foreign(const ModuleSeq *seq, const Launch &l, int which, CombNode d, DomainId to,
					       const std::vector<CombNode> &skip) const
	{
		if (skip.empty())
			return foreign_domains(l, which, d, to);
		std::vector<DomainId> result;
		for (auto &arc : seq->comb().in(d)) {
			if (std::find(skip.begin(), skip.end(), arc.to) != skip.end())
				continue;
			for (DomainId domain : foreign_domains(l, which, arc.to, to))
				if (std::find(result.begin(), result.end(), domain) == result.end())
					result.push_back(domain);
		}
		std::sort(result.begin(), result.end());
		return result;
	}

	// The source of each domain a net carries, by design name: what the
	// instance on the other side of a port is told.
	LaunchLabels labels_of(uint32_t ci, const Launch &l, CombNode net) const
	{
		const ModuleSeq *seq = dc.instances_[ci].seq;
		LaunchLabels labels;
		for (DomainId domain : sets[l.set[net]]) {
			std::string name = design_name(ci, find_source_if(seq, l, net, [&](DomainId d) { return d == domain; }));
			if (!name.empty())
				labels.push_back({domain, name});
		}
		return labels;
	}

	// True when the net is a port or an instance pin: a label on it was put
	// there by another instance and is already a design-level name.
	static bool is_port_net(const ModuleGraph &g, CombNode n)
	{
		for (BitId bit : g.net_bits(NetId(n))) {
			if (g.sigbit(bit).wire->port_input)
				return true;
			for (auto &pin : g.drivers(bit))
				if (g.node(pin.node).kind == NodeKind::Cell && !pin.port.empty() && g.module()->design->module(g.node(pin.node).cell->type))
					return true;
		}
		return false;
	}

	// Record a finding of a design-level rule, on bit `dest` of an instance.
	void add_finding(const std::string &rule, const std::string &kind, uint32_t ci, BitId dest, const std::string &text,
			 std::vector<std::string> pins = {}, const std::string &source_src = "")
	{
		if (!wants(rule.c_str()))
			return; // the analysis ran for another rule
		const ModuleGraph *graph = &dc.instances_[ci].seq->graph();
		dc.by_module_[graph].push_back(uint32_t(dc.findings_.size()));
		dc.findings_.push_back(DesignFinding{rule, kind, ci, dest, text, std::move(pins), source_src});
	}

	std::string domain_list(const std::vector<DomainId> &domains, bool reset) const
	{
		std::string text;
		for (DomainId d : domains)
			text += (text.empty() ? "" : ", ") + dc.domain_name(d, reset);
		return text;
	}

	enum CrossingKind { SingleFlop, Logic, Memory };
	static constexpr const char *kNoSecondStage = "no second stage";

	// ---- the constraints (checks/sdc_check.cc) ---------------------------
	bool sdc_bound = false;              // the clocks of the file were found in the design
	std::vector<int> sdc_domain_clock;   // per clock domain: index into sdc->clocks, or -1
	struct SdcPair {
		size_t crossings = 0, unsynchronized = 0;
		uint32_t ci = 0;
		BitId bit = 0;
	};
	std::map<std::pair<int, int>, SdcPair> sdc_pairs; // (from clock, to clock), not declared asynchronous
	// The registers a `set_false_path -to` or `set_max_delay -datapath_only
	// -to` of the file ends on: (instance, net of the register).
	std::set<std::pair<uint32_t, uint32_t>> sdc_cut;
	// The registers a `set_bus_skew` or a `set_max_delay -datapath_only`
	// names: the skew between their bits stays bounded.
	std::set<std::pair<uint32_t, uint32_t>> sdc_bounded;
	// The pairs of clocks of the file (from, to) that some signal crosses
	// between: a clock cut with no such pair, either way, matches nothing.
	std::set<std::pair<int, int>> sdc_crossed;
	bool sdc_crossings_seen = false; // the clock crossings were looked for
	// True when both domains are clocks of the constraints and nothing
	// declares them asynchronous; the crossing is then counted for `sdc`.
	bool sdc_related(DomainId from, DomainId to, uint32_t ci, BitId bit, bool unsynchronized)
	{
		if (from == kNoDomain || to == kNoDomain || from >= sdc_domain_clock.size() || to >= sdc_domain_clock.size())
			return false;
		int cf = sdc_domain_clock[from], ct = sdc_domain_clock[to];
		if (cf < 0 || ct < 0 || cf == ct)
			return false;
		// The outputs of a clock generator and the clock at its input are
		// synchronous to each other, and timed so: nothing to declare and
		// nothing to synchronize.
		auto family = [&](int c) { return dc.sdc->clocks[c].derived_from >= 0 ? dc.sdc->clocks[c].derived_from : c; };
		if (family(cf) == family(ct))
			return true;
		// Signals cross from cf to ct (whatever covers it): a clock cut
		// between clocks that exchange nothing matches nothing.
		sdc_crossed.insert({cf, ct});
		// A path the constraints cut at this register is not timed.
		if (!sdc_cut.empty() && sdc_cut.count({ci, uint32_t(dc.instances_[ci].seq->graph().net(bit))}))
			return false;
		if (sdc_asynchronous(*dc.sdc, dc.sdc->clocks[cf].name, dc.sdc->clocks[ct].name))
			return false;
		if (sdc_clock_cut(*dc.sdc, dc.sdc->clocks[cf].name, dc.sdc->clocks[ct].name))
			return false;
		SdcPair &pair = sdc_pairs[{cf, ct}];
		if (pair.crossings++ == 0) {
			pair.ci = ci;
			pair.bit = bit;
		}
		pair.unsynchronized += unsynchronized;
		return true;
	}

	// A clock (`cdc`) or reset (`rdc`) domain crossing.
	void add_crossing(CrossingKind kind, bool reset, uint32_t ci, BitId dest, const std::vector<DomainId> &from_domains, DomainId to_domain,
			  const std::pair<std::string, bool> &found, const std::string &why)
	{
		const std::string &source = found.first;
		// With constraints, two clocks they do not declare asynchronous
		// are timed as one: no crossing to synchronize.  The pair is what
		// rule `sdc` reports, once.
		std::vector<DomainId> asynchronous = from_domains;
		if (!reset && sdc_bound) {
			asynchronous.clear();
			for (DomainId d : from_domains)
				if (!sdc_related(d, to_domain, ci, dest, true))
					asynchronous.push_back(d);
			if (asynchronous.empty())
				return;
		}
		std::string from = domain_list(asynchronous, reset), to = dc.domain_name(to_domain, reset);
		std::string what = source.empty() ? "a signal" : source;
		const char *domain = reset ? "reset" : "clock";
		std::vector<std::string> pins = {stringf("from %s %s", domain, from), stringf("to %s %s", domain, to)};
		if (!source.empty())
			pins.push_back("source " + source);
		// A mark of intent (ASYNC_REG) is for the first flop of a
		// synchronizer.  When the flop is seen not to be one (what it
		// captures goes on into logic, to another clock, or nowhere), the
		// mark does not waive the finding (check.cc).
		if (kind == SingleFlop && !reset && why != "its output leaves the module" && why != "its output enters an instance")
			pins.push_back(kNoSecondStage);
		// "in clock clk_b" / "reset by rst_b_n" / "with no asynchronous reset"
		std::string where = !reset ? "in clock " + to : to_domain == kNoDomain ? "with no asynchronous reset" : "reset by " + to;
		std::string launched = reset ? "which " + from + " resets" : "from clock " + from;
		std::string text = kind == Memory ? stringf("%s is written in clock %s and read through a port clocked by %s", what, from, to)
						  : stringf("register %s captures %s, %s, with no synchronizer: %s", where, what, launched, why);
		add_finding(reset ? "rdc" : "cdc", kind == SingleFlop ? "single_flop" : kind == Logic ? "logic" : "memory", ci, dest, text, pins, source_src(ci, found));
	}

	// `clocks` is the clock launch of the same instance: a path that already
	// crosses clock domains is a clock crossing, and is not reported a
	// second time as a reset one.
	void find_crossings(uint32_t ci, int which, const Launch &l, const Launch &clocks)
	{
		const ModuleSeq *seq = dc.instances_[ci].seq;
		const ModuleGraph &g = seq->graph();
		bool reset = which == RESET;
		for (uint32_t r = 0; r < seq->regs().size(); r++) {
			const ModuleSeq::Reg &reg = seq->regs()[r];
			DomainId to = ctx[ci].reg_domain[which][r];
			DomainId clock = ctx[ci].reg_domain[CLOCK][r];
			if (clock == kNoDomain)
				continue;
			// With no asynchronous reset it is not the end of a reset
			// crossing (see propagate()); -all shows it as one.
			if (reset && to == kNoDomain && !report_all)
				continue;
			auto is_clock_crossing = [&](CombNode node) { return reset && carries_foreign(clocks, CLOCK, node, clock); };
			for (CombNode control : reg.controls)
				if (control != none && carries_foreign(l, which, control, to) && !is_clock_crossing(control))
					add_crossing(Logic, reset, ci, reg.q, foreign_domains(l, which, control, to), to,
						     find_source(seq, l, which, control, to), "it is used as an enable or reset");
			if (reg.d == none || !carries_foreign(l, which, reg.d, to) || is_clock_crossing(reg.d))
				continue;
			// Clock crossings: not what only the reset test brings.
			const std::vector<CombNode> skip = reset ? std::vector<CombNode>() : reset_tests(ci, seq, l, reg, to);
			const std::vector<DomainId> foreign = captured_foreign(seq, l, which, reg.d, to, skip);
			if (foreign.empty())
				continue;
			CombNode source = none;
			std::string why;
			if (!direct_source(seq, l, which, reg.d, CombNode(g.net(reg.q)), to, source, why, skip)) {
				size_t before = dc.findings_.size();
				add_crossing(Logic, reset, ci, reg.q, foreign, to, find_source(seq, l, which, reg.d, to, skip), why);
				// A register that holds its value and loads under conditions
				// that are all of its own clock: the multi-cycle path
				// formulation, if one of them was synchronized from the
				// clock of the data (checks/reconv.cc).
				if (!reset && dc.findings_.size() == before + 1) {
					bool holds = false, clean = true;
					std::vector<CombNode> conditions = load_conditions(seq, reg, skip, holds);
					for (CombNode n : conditions)
						clean = clean && !carries_foreign(l, which, n, to);
					if (holds && !conditions.empty() && clean)
						single_flops.push_back({ci, r, before, foreign, to, skip, true});
				}
				continue;
			}
			if (!has_second_stage(ci, which, r, why)) {
				size_t before = dc.findings_.size();
				add_crossing(SingleFlop, reset, ci, reg.q, foreign, to, find_source(seq, l, which, source, to), why);
				if (!reset && dc.findings_.size() == before + 1)
					single_flops.push_back({ci, r, before, foreign, to, skip, false});
			} else if (!reset) {
				// A legal synchronizer: remember what comes out of it.
				const std::vector<DomainId> &from = foreign;
				// ... unless its first flop has a load enable (Golson, SNUG
				// 2014, 5.6): the flop that goes metastable then feeds its
				// own input through the hold multiplexer, and what resolves
				// is that loop, not a flop with a full cycle to settle.
				bool holds = false;
				std::string from_names;
				for (DomainId d : from)
					from_names += (from_names.empty() ? "" : ", ") + dc.domain_name(d);
				bool related = sdc_bound; // with constraints: only clocks they declare asynchronous
				if (sdc_bound)
					for (DomainId d : from) {
						bool timed = sdc_related(d, to, ci, reg.q, false); // counts the crossing: once
						related = related && timed;
					}
				if (wants("cdc") && !related && !load_conditions(seq, reg, skip, holds).empty() && holds)
					add_finding("cdc", "sync_enable", ci, reg.q,
						    stringf("first flop of a synchronizer from clock %s into clock %s has a load enable: while it holds, a "
							    "metastable value goes round through its own input. Synchronize every cycle and apply the "
							    "enable after the synchronizer",
							    from_names, dc.domain_name(to)),
						    {"from clock " + from_names, "to clock " + dc.domain_name(to)});
				tags.push_back(SyncTag{from.size() == 1 ? from[0] : kNoDomain, to,
						       design_name(ci, find_source(seq, l, which, source, to)), ci, reg.q,
						       launching_root(ci, source)});
				if (const std::vector<uint32_t> *launchers = seq->regs_driving(source)) {
					bool flag = !launchers->empty();
					for (uint32_t lr : *launchers) {
						const ModuleSeq::Reg &lreg = seq->regs()[lr];
						flag = flag && !lreg.async.empty();
						// Its next value depends on nothing but that reset.
						std::vector<CombNode> todo;
						std::set<CombNode> seen;
						if (lreg.d != none)
							todo.push_back(lreg.d);
						CombNode own = CombNode(seq->graph().net(lreg.q));
						while (flag && !todo.empty()) {
							CombNode n = todo.back();
							todo.pop_back();
							if (n == own || !seen.insert(n).second ||
							    std::find(lreg.async.begin(), lreg.async.end(), n) != lreg.async.end())
								continue;
							if (seen.size() > 64 || (seq->comb().in(n).empty() && n != lreg.d))
								flag = false;
							for (auto &arc : seq->comb().in(n))
								todo.push_back(arc.to);
						}
					}
					tags.back().reset_flag = flag;
				}
				RegRef last = sync_chain_end(ci, r);
				const ModuleSeq *lseq = dc.instances_[last.first].seq;
				ctx[last.first].tag_seeds.push_back({CombNode(lseq->graph().net(lseq->regs()[last.second].q)), uint32_t(tags.size() - 1)});
			}
		}
		if (reset)
			return;
		// A memory read through a clocked port, in another clock than the
		// one that writes it.
		for (auto &read : seq->mem_reads()) {
			DomainId to = clock_domain(ci, read.clock);
			if (to == kNoDomain)
				continue;
			std::vector<DomainId> from;
			auto writers = seq->mem_write_clocks().find(read.memid);
			if (writers != seq->mem_write_clocks().end())
				for (CombNode clock : writers->second) {
					DomainId domain = clock_domain(ci, clock);
					if (domain != kNoDomain && domain != to && std::find(from.begin(), from.end(), domain) == from.end())
						from.push_back(domain);
				}
			if (from.empty())
				continue;
			std::string label = "memory " + (read.memid.rfind("\\", 0) == 0 ? read.memid.substr(1) : read.memid);
			for (auto bit : read.cell->getPort(ID::DATA))
				if (bit.wire != nullptr)
					add_crossing(Memory, false, ci, g.bit_id(bit), from, to, {label, false}, "");
		}
	}

	// What enters each instance below, now that everything in this one is
	// known.
	void seed_children(uint32_t ci, int which, const Launch &l)
	{
		const ModuleSeq *seq = dc.instances_[ci].seq;
		for (uint32_t i = 0; i < seq->insts().size(); i++) {
			int child = ctx[ci].children[i];
			if (child < 0)
				continue;
			const ModuleSeq::Inst &inst = seq->insts()[i];
			const ModuleGraph &cgraph = inst.child->graph();
			for (auto &conn : inst.cell->connections()) {
				RTLIL::Wire *port = cgraph.module()->wire(conn.first);
				if (port == nullptr || !port->port_input)
					continue;
				BitId base = cgraph.wire_base(port);
				for (int k = 0; k < conn.second.size() && k < port->width; k++) {
					CombNode net = seq->net_of(conn.second[k]);
					if (net == none || l.set[net] == 0)
						continue;
					ctx[child].in_seed[which][base + k] = {l.set[net], is_pure(seq, l, net)};
					if (which != TAG)
						ctx[child].in_label[which][base + k] = labels_of(ci, l, net);
				}
			}
		}
	}

	// Elaborate the design and trace its clocks and resets.
	void trace(const DesignGraph &design, const DesignSeq &seqs)
	{
		// A top module is one no other module of the design instantiates.
		std::vector<const ModuleSeq *> tops;
		for (auto &graph : design.modules())
			if (design.instances_of(graph->module()).empty())
				if (const ModuleSeq *seq = seqs.of(graph.get()))
					tops.push_back(seq);
		for (auto top : tops)
			add_instance(top, -1, 0, tops.size() > 1 ? readable_module_name(top->graph().module()) : "", false);
		assign_domains();
	}

	// Find the clock (`cdc`) and reset (`rdc`) domain crossings.
	void cross(const std::set<std::string> &rules, bool all)
	{
		enabled = rules;
		report_all = all_unreset = all;
		Profile &profile = Profile::get();
		// The constraints first: they say what the clocks are, and which
		// of them are asynchronous to each other.
		if (dc.sdc != nullptr)
			sdc_bind(*this);
		profile.lap("4 sdc");
		find_partial_resets();
		// Every rule here needs the clock launch domains; `rdc` also needs
		// the reset ones.
		// Rules that only need the traced clocks.
		for (uint32_t ci = 0; ci < ctx.size(); ci++)
			if (!dc.instances_[ci].trusted && wants("clkdata"))
				clkdata_instance(*this, ci);
		if (wants("clkdata"))
			clkdata_finish(*this);
		profile.lap("4 clkdata");
		if (wants("rstclk"))
			rstclk_run(*this);
		profile.lap("4 rstclk");
		for (uint32_t ci = 0; ci < ctx.size(); ci++)
			if (!dc.instances_[ci].trusted && wants("clkgate"))
				clkgate_instance(*this, ci);
		profile.lap("4 clkgate");
		for (uint32_t ci = 0; ci < ctx.size(); ci++)
			if (wants("looppath"))
				looppath_instance(*this, ci);
		if (wants("rstglitch") || wants("rstmix") || wants("rstenable") || wants("xctrl") || wants("dftnoreset") || wants("rststyle") ||
		    wants("clkedge")) {
			for (uint32_t ci = 0; ci < ctx.size(); ci++)
				reset_rules_instance(*this, ci);
			reset_rules_finish(*this);
		}
		profile.lap("4 reset rules");
		if (wants("dftclk") || wants("dftrst") || wants("dftscore") || wants("dftscan"))
			dft_run(*this);
		if (wants("dftx") || wants("dftscore"))
			dftx_run(*this);
		if (wants("dftlatch") || wants("dfttri") || wants("dftpulse"))
			dft_structures_run(*this);
		if (wants("dftscore"))
			dftscore_run(*this);
		profile.lap("4 dft");
		profile.lap("4 looppath");
		if (wants("depth"))
			depth_run(*this, dc.max_depth);
		profile.lap("4 depth");
		if (wants("connspec"))
			connspec_run(*this);
		profile.lap("4 connspec");
		if (wants("power"))
			power_run(*this);
		profile.lap("4 power");
		bool want_tags = wants("reconv") || wants("cdcbus") || wants("cdc") || wants("cdcpulse") || wants("cdcdup"); // cdc: the enables of its single-flop crossings
		bool want_clock = wants("cdc") || wants("rdc") || wants("rstsync") || wants("oneclock") || want_tags || (wants("sdc") && sdc_bound);
		bool want_reset = wants("rdc");
		if (!want_clock) {
			if (dc.sdc != nullptr)
				sdc_finish(*this);
			return;
		}
		// An instance comes after the one above it, so walking backwards
		// handles every instance before the one that contains it.
		for (uint32_t ci = uint32_t(ctx.size()); ci-- > 0;) {
			Launch clocks = summarize_outputs(ci, CLOCK);
			if (want_reset)
				summarize_outputs(ci, RESET, &clocks);
		}
		profile.lap("4 launch domains");
		for (uint32_t ci = 0; ci < ctx.size(); ci++) {
			bool trusted = dc.instances_[ci].trusted;
			Launch clocks = propagate(ci, CLOCK, true);
			seed_children(ci, CLOCK, clocks);
			Launch resets;
			if (want_reset) {
				resets = propagate(ci, RESET, true, &clocks);
				seed_children(ci, RESET, resets);
			}
			if (trusted)
				continue;
			if (wants("cdc") || want_tags) {
				find_crossings(ci, CLOCK, clocks, clocks);
				sdc_crossings_seen = true;
			}
			if (wants("rdc"))
				find_crossings(ci, RESET, resets, clocks);
			if (wants("rstsync"))
				rstsync_instance(*this, ci, clocks);
			if (wants("oneclock"))
				oneclock_instance(*this, ci);
		}
		if (wants("rstsync"))
			rstsync_finish(*this);
		profile.lap("4 cdc, rdc, rstsync");
		if (want_tags)
			trace_synchronized();
		profile.lap("4 reconv, cdcbus");
		if (dc.sdc != nullptr)
			sdc_finish(*this);
		profile.lap("4 sdc");
	}

	// The register that drives `net` of instance `ci`, as a global root: in
	// the instance, or above it through ports and wires.  -1 when the net
	// is not a register output.
	int64_t launching_root(uint32_t ci, CombNode net)
	{
		const ModuleSeq *seq = dc.instances_[ci].seq;
		if (const std::vector<uint32_t> *regs = seq->regs_driving(net))
			if (regs->size() == 1)
				return int64_t(named_root(ci, seq->regs()[(*regs)[0]].q));
		const GTrace &t = gtrace(ci, net, ModuleSeq::Trace::Clock);
		if (t.dividers.size() == 1 && !t.through_logic && !t.has_direct_root)
			return int64_t(t.dividers[0]);
		return -1;
	}

	// Carry every synchronized signal through logic and ports, and look at
	// where several of them meet.
	void trace_synchronized()
	{
		// What comes out of a trusted synchronizer module is synchronized,
		// whatever is inside.
		// The clocks of the registers inside each outermost trusted instance.
		// One clock: flops in a row, each bit synchronized on its own (a
		// two-flop synchronizer of some width).  Two or more: the module holds
		// state on both sides (a handshake, a FIFO, a pulse synchronizer) and
		// what comes out of it was made to be used together: one signal.
		std::map<uint32_t, std::set<DomainId>> trusted_clocks;
		for (uint32_t ci = 0; ci < ctx.size(); ci++) {
			int32_t top = -1;
			for (int32_t up = int32_t(ci); up >= 0; up = dc.instances_[up].parent)
				if (dc.instances_[up].trusted)
					top = up;
			if (top < 0)
				continue;
			for (DomainId d : ctx[ci].reg_domain[CLOCK])
				if (d != kNoDomain)
					trusted_clocks[uint32_t(top)].insert(d);
		}
		for (uint32_t ci = 0; ci < ctx.size(); ci++) {
			const Instance &inst = dc.instances_[ci];
			if (!inst.trusted || (inst.parent >= 0 && dc.instances_[inst.parent].trusted))
				continue;
			const ModuleGraph &g = inst.seq->graph();
			bool together = trusted_clocks[ci].size() >= 2;
			std::map<DomainId, uint32_t> shared; // receiving clock -> the one tag of this instance
			std::map<std::pair<DomainId, int>, uint32_t> shared_bit; // ... per bit of the one input
			// Flops in a row: the input each output bit was synchronized
			// from, when one input wire carries everything that comes from
			// another clock (`d_i` of a synchronizer `d_i -> q_o`).
			RTLIL::Wire *foreign_in = nullptr;
			bool one_input = !together && inst.parent >= 0;
			if (one_input)
				for (auto &in : ctx[ci].in_seed[CLOCK]) {
					RTLIL::Wire *w = g.sigbit(in.first).wire;
					if (!w->port_input || in.second.second == false)
						continue;
					bool local = true; // every domain it carries is a clock of the synchronizer
					for (DomainId d : sets[in.second.first])
						local = local && trusted_clocks[ci].count(d);
					if (local)
						continue;
					if (foreign_in != nullptr && foreign_in != w)
						one_input = false;
					foreign_in = w;
				}
			one_input = one_input && foreign_in != nullptr;
			for (auto wire : g.wires()) {
				if (!wire->port_output)
					continue;
				for (int k = 0; k < wire->width; k++) {
					BitId bit = g.wire_base(wire) + k;
					auto clock = ctx[ci].out_seed[CLOCK].find(bit);
					if (clock == ctx[ci].out_seed[CLOCK].end() || sets[clock->second.first].size() != 1)
						continue;
					// Where it came from: the one other clock domain that
					// reaches the inputs of the synchronizer, if there is one.
					DomainId to = sets[clock->second.first][0];
					std::set<DomainId> sources;
					for (auto &in : ctx[ci].in_seed[CLOCK])
						for (DomainId d : sets[in.second.first])
							if (d != to)
								sources.insert(d);
					// Nothing from another clock goes in: whatever the
					// module is called, it synchronizes nothing here (a
					// synchronous RAM named `mem_1rw_sync`).
					if (sources.empty())
						continue;
					uint32_t tag = uint32_t(tags.size());
					// Several outputs made from the same synchronized bit
					// (the level and the two edges of `sync_wedge`) are
					// one synchronized signal.
					bool same_input = one_input && foreign_in->width == wire->width;
					auto per_bit = std::make_pair(to, k);
					if (together && shared.count(to))
						tag = shared[to];
					else if (same_input && shared_bit.count(per_bit))
						tag = shared_bit[per_bit];
					else {
						tags.push_back(SyncTag{sources.size() == 1 ? *sources.begin() : kNoDomain, to, qualified(ci, bit_name(g.sigbit(bit))), ci, bit});
						const ModuleSeq *pseq = one_input ? dc.instances_[inst.parent].seq : nullptr;
						RTLIL::Cell *cell = one_input ? pseq->insts()[inst.inst].cell : nullptr;
						if (cell != nullptr && foreign_in->width == wire->width && cell->hasPort(foreign_in->name) &&
						    k < cell->getPort(foreign_in->name).size()) {
							RTLIL::SigBit actual = cell->getPort(foreign_in->name)[k];
							int64_t launch = actual.wire != nullptr ? launching_root(uint32_t(inst.parent), pseq->net_of(actual)) : -1;
							tags.back().launch = launch;
							if (launch >= 0)
								tags.back().source = dc.root_names_[size_t(launch)];
							else if (actual.wire != nullptr)
								tags.back().source = qualified(uint32_t(inst.parent), bit_name(actual));
						}
					}
					if (together)
						shared[to] = tag;
					else if (same_input)
						shared_bit[per_bit] = tag;
					ctx[ci].out_seed[TAG][bit] = {set_id({DomainId(tag)}), true};
				}
			}
		}
		for (uint32_t ci = uint32_t(ctx.size()); ci-- > 0;)
			if (!dc.instances_[ci].trusted)
				summarize_outputs(ci, TAG);
		for (uint32_t ci = 0; ci < ctx.size(); ci++) {
			if (dc.instances_[ci].trusted)
				continue;
			Launch synced = propagate(ci, TAG, true);
			seed_children(ci, TAG, synced);
			reconv_instance(*this, ci, synced);
			qualified_instance(*this, ci, synced);
		}
		if (wants("cdcpulse"))
			cdcpulse_finish(*this);
		if (wants("cdcdup"))
			cdcdup_finish(*this);
	}

	// Scratch space of the rules in their own files.
	struct ClockUse {
		size_t bits = 0;
		uint32_t instance = 0;
		BitId bit = 0;
	};
	// description of a clock computed from register outputs -> its flops
	std::map<std::string, ClockUse> clkdata_generated;
	std::map<std::string, ClockUse> rstglitch_computed; // by the registers it is computed from
	std::map<std::string, ClockUse> rstglitch_gated;    // by the register and the inputs it is computed from (-all)
	struct RstSyncUse {
		size_t bits = 0;
		uint32_t instance = 0;
		BitId bit = 0;
	};
	// (reset roots, generating clock or kNoDomain, clock of the flops) -> use
	std::map<std::tuple<std::vector<uint32_t>, DomainId, DomainId>, RstSyncUse> rstsync_uses;
};

} // namespace checkrtl
YOSYS_NAMESPACE_END

#endif
