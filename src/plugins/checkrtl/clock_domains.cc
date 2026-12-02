// checkrtl: clock-domain analysis.  See clock_domains.h.

#include "clock_domains.h"

#include <algorithm>
#include <fstream>
#include <sstream>

#include "kernel/ff.h"
#include "libs/json11/json11.hpp"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

// ---------------------------------------------------------------------------
// Synchronizer modules
// ---------------------------------------------------------------------------

std::string module_base_name(const RTLIL::Module *module)
{
	std::string name = module->name.unescape();
	if (name.rfind("$paramod", 0) == 0) {
		size_t start = name.find('\\');
		if (start != std::string::npos) {
			size_t end = name.find('\\', start + 1);
			return name.substr(start + 1, end == std::string::npos ? std::string::npos : end - start - 1);
		}
	}
	return name;
}

bool SyncModules::matches(const RTLIL::Module *module) const
{
	std::string name = module_base_name(module);
	std::string lower = name;
	std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return char(std::tolower(c)); });
	if (lower.find("_sync") != std::string::npos)
		return true;
	for (auto &pattern : patterns)
		if (patmatch(pattern.c_str(), name.c_str()))
			return true;
	return false;
}

std::string SyncModules::load_json(const std::string &filename)
{
	std::ifstream in(filename);
	if (!in)
		return "cannot read '" + filename + "'";
	std::stringstream text;
	text << in.rdbuf();
	std::string error;
	json11::Json json = json11::Json::parse(text.str(), error);
	if (!error.empty())
		return filename + ": " + error;
	const json11::Json &list = json.is_object() ? json["synchronizers"] : json;
	if (!list.is_array())
		return filename + ": expected a list of module names, or {\"synchronizers\": [...]}";
	for (auto &item : list.array_items()) {
		if (!item.is_string())
			return filename + ": a module name must be a string";
		patterns.push_back(item.string_value());
	}
	return "";
}

// ---------------------------------------------------------------------------
// One module, on its own
// ---------------------------------------------------------------------------

static void add_all(std::vector<uint32_t> &into, const std::vector<uint32_t> &from)
{
	into.insert(into.end(), from.begin(), from.end());
	std::sort(into.begin(), into.end());
	into.erase(std::unique(into.begin(), into.end()), into.end());
}

static bool is_edge(RTLIL::SyncType type)
{
	return type == RTLIL::SyncType::STp || type == RTLIL::SyncType::STn || type == RTLIL::SyncType::STe;
}

ModuleSeq::ModuleSeq(const ModuleGraph &graph, const CombGraph &comb, const DesignGraph &design, const DesignSeq &children,
		     const SyncModules &sync_modules)
	: graph_(graph), comb_(comb)
{
	auto add_reg = [&](const RTLIL::SigBit &q, const RTLIL::SigBit &d, CombNode clock, std::vector<CombNode> controls,
			   const std::vector<CombNode> &async) {
		if (q.wire == nullptr)
			return;
		uint32_t index = uint32_t(regs_.size());
		regs_.push_back(Reg{graph_.bit_id(q), net_of(d), std::move(controls), clock, async});
		const Reg &reg = regs_.back();
		regs_by_q_[net_of(q)].push_back(index);
		if (reg.d != none)
			regs_by_d_[reg.d].push_back(index);
		for (CombNode control : reg.controls)
			if (control != none)
				regs_by_d_[control].push_back(index);
	};

	// --- registers and memory writes described by processes
	for (auto &it : graph_.module()->processes) {
		RTLIL::Process *proc = it.second;
		ProcessTiming timing = process_timing(graph_, proc);
		if (!timing.clocked)
			continue;
		CombNode clock = timing.clock_known ? net_of(timing.clock) : none;
		std::vector<CombNode> async;
		for (auto &control : timing.async_controls)
			async.push_back(net_of(control));
		bool first = true;
		for (auto sync : proc->syncs) {
			if (!is_edge(sync->type))
				continue;
			// Every edge rule of a flop lists the same updates: take the first.
			if (first)
				for (auto &action : sync->actions) {
					int width = std::min(action.first.size(), action.second.size());
					for (int k = 0; k < width; k++)
						add_reg(action.first[k], action.second[k], clock, {}, async);
				}
			first = false;
			for (auto &memwr : sync->mem_write_actions)
				if (clock != none)
					mem_write_clocks_[graph_.module()->twines().str(memwr.memid)].push_back(clock);
		}
	}

	// --- flip-flop cells, memory ports, instances
	for (auto cell : graph_.module()->cells()) {
		if (cell->is_builtin_ff()) {
			FfData ff(nullptr, cell);
			if (!ff.has_clk || ff.sig_clk.size() != 1)
				continue;
			std::vector<CombNode> controls;
			if (ff.has_ce)
				for (auto bit : ff.sig_ce)
					controls.push_back(net_of(bit));
			if (ff.has_srst)
				for (auto bit : ff.sig_srst)
					controls.push_back(net_of(bit));
			std::vector<CombNode> async;
			if (ff.has_arst)
				async.push_back(net_of(ff.sig_arst[0]));
			if (ff.has_aload)
				async.push_back(net_of(ff.sig_aload[0]));
			for (int k = 0; k < ff.sig_q.size() && k < ff.sig_d.size(); k++) {
				std::vector<CombNode> bit_async = async;
				if (ff.has_sr) {
					bit_async.push_back(net_of(ff.sig_set[k]));
					bit_async.push_back(net_of(ff.sig_clr[k]));
				}
				add_reg(ff.sig_q[k], ff.sig_d[k], net_of(ff.sig_clk[0]), controls, bit_async);
			}
			continue;
		}
		bool is_write = cell->type.in(ID($memwr), ID($memwr_v2));
		bool is_read = cell->type.in(ID($memrd), ID($memrd_v2));
		if (is_write || is_read) {
			std::string memid = cell->getParam(ID::MEMID).decode_string();
			bool clocked = cell->getParam(ID::CLK_ENABLE).as_bool() && cell->getPort(ID::CLK).size() == 1;
			CombNode clock = clocked ? net_of(cell->getPort(ID::CLK)[0]) : none;
			if (is_read)
				mem_reads_.push_back({cell, memid, clock});
			else if (clock != none)
				mem_write_clocks_[memid].push_back(clock);
			continue;
		}
		RTLIL::Module *type = design.design()->module(cell->type);
		if (type == nullptr)
			continue;
		const ModuleSeq *child = children.of(design.graph(type));
		if (child == nullptr)
			continue;
		uint32_t index = uint32_t(insts_.size());
		insts_.push_back({cell, child, sync_modules.matches(type)});
		for (auto &conn : cell->connections()) {
			RTLIL::Wire *port = type->wire(conn.first);
			if (port == nullptr || !port->port_output)
				continue;
			BitId base = child->graph().wire_base(port);
			for (int i = 0; i < conn.second.size() && i < port->width; i++)
				if (conn.second[i].wire != nullptr)
					child_outputs_[net_of(conn.second[i])].push_back({index, base + i});
		}
	}
}

uint32_t ModuleSeq::root_id(LocalRoot::Kind kind, BitId bit, uint32_t inst, uint32_t child_root) const
{
	auto key = std::make_tuple(int(kind), bit, inst, child_root);
	auto it = root_ids_.find(key);
	if (it != root_ids_.end())
		return it->second;
	roots_.push_back(LocalRoot{kind, bit, inst, child_root});
	return root_ids_[key] = uint32_t(roots_.size() - 1);
}

// Where a net comes from, read as a clock or as a reset: walk back through
// combinational logic and through child instances.  At a register output a
// clock continues from the register's clock (a divided clock), a reset from
// the register's own asynchronous reset (a reset synchronizer), or stops when
// the register has none.
const ModuleSeq::Traced &ModuleSeq::trace(CombNode start, Trace mode) const
{
	static const Traced empty;
	if (start == none)
		return empty;
	int m = int(mode);
	auto memo = trace_memo_[m].find(start);
	if (memo != trace_memo_[m].end())
		return memo->second;
	if (!trace_in_progress_[m].insert(start).second)
		return empty; // depends on itself: no new root on this path
	Traced result;
	auto merge = [&](const Traced &other) {
		add_all(result.roots, other.roots);
		add_all(result.dividers, other.dividers);
		result.through_logic = result.through_logic || other.through_logic;
		result.through_loop = result.through_loop || other.through_loop;
	};
	std::set<CombNode> seen = {start};
	std::vector<CombNode> stack = {start};
	while (!stack.empty()) {
		CombNode n = stack.back();
		stack.pop_back();
		if (comb_.loop_of(n) != 0)
			result.through_loop = true;
		bool from_child = false;
		if (comb_.is_net(n)) {
			auto q = regs_by_q_.find(n);
			if (q != regs_by_q_.end()) {
				for (uint32_t reg : q->second) {
					if (mode == Trace::Clock) {
						// A divided / generated clock: synchronous to its source.
						add_all(result.dividers, {root_id(LocalRoot::Register, regs_[reg].q, 0, 0)});
						merge(trace(regs_[reg].clock, mode));
					} else if (regs_[reg].async.empty()) {
						// A reset produced by synchronous logic: its own source.
						add_all(result.roots, {root_id(LocalRoot::Internal, regs_[reg].q, 0, 0)});
					} else {
						for (CombNode control : regs_[reg].async)
							merge(trace(control, mode));
					}
				}
				continue;
			}
			auto outs = child_outputs_.find(n);
			if (outs != child_outputs_.end()) {
				from_child = true;
				for (auto &out : outs->second) {
					const Inst &inst = insts_[out.first];
					const Traced &inner = inst.child->trace(CombNode(inst.child->graph().net(out.second)), mode);
					result.through_logic = result.through_logic || inner.through_logic;
					result.through_loop = result.through_loop || inner.through_loop;
					for (uint32_t divider : inner.dividers)
						add_all(result.dividers, {root_id(LocalRoot::Child, 0, out.first, divider)});
					for (uint32_t child_root : inner.roots) {
						const LocalRoot &r = inst.child->root(child_root);
						if (r.kind != LocalRoot::Port) {
							add_all(result.roots, {root_id(LocalRoot::Child, 0, out.first, child_root)});
							continue;
						}
						// An input of the child: follow what is connected to it.
						RTLIL::SigBit port_bit = inst.child->graph().sigbit(r.bit);
						if (!inst.cell->hasPort(port_bit.wire->name))
							continue;
						const RTLIL::SigSpec &actual = inst.cell->getPort(port_bit.wire->name);
						if (port_bit.offset < actual.size())
							merge(trace(net_of(actual[port_bit.offset]), mode));
					}
				}
			}
		}
		Range<CombGraph::Arc> preds = comb_.in(n);
		if (preds.empty()) {
			if (!comb_.is_net(n) || from_child)
				continue;
			// Where the walk ends: a module input, or something with no
			// combinational source (an undriven net, a black box output).
			BitId input = BitId(-1), first = graph_.net_bits(NetId(n))[0];
			bool constant = false;
			for (BitId bit : graph_.net_bits(NetId(n)))
				for (auto &pin : graph_.drivers(bit)) {
					if (pin.role == PinRole::PortInput && input == BitId(-1))
						input = bit;
					constant = constant || pin.role == PinRole::ConnectConst;
				}
			if (input != BitId(-1))
				add_all(result.roots, {root_id(LocalRoot::Port, input, 0, 0)});
			else if (!constant)
				add_all(result.roots, {root_id(LocalRoot::Internal, first, 0, 0)});
			continue;
		}
		for (auto &arc : preds) {
			// A plain copy, or the pass-through of a child, is wiring;
			// anything else on the way is gating.
			if (!arc.copy)
				result.through_logic = true;
			if (seen.insert(arc.to).second)
				stack.push_back(arc.to);
		}
	}
	trace_in_progress_[m].erase(start);
	return trace_memo_[m][start] = result;
}

DesignSeq::DesignSeq(const DesignGraph &design, const DesignCombGraph &comb, const SyncModules &sync_modules)
{
	for (auto graph : design.bottom_up())
		if (const CombGraph *cg = comb.of(graph))
			seqs_[graph] = std::make_unique<ModuleSeq>(*graph, *cg, design, *this, sync_modules);
}

const ModuleSeq *DesignSeq::of(const ModuleGraph *graph) const
{
	auto it = seqs_.find(graph);
	return it == seqs_.end() ? nullptr : it->second.get();
}

// ---------------------------------------------------------------------------
// The design, elaborated
// ---------------------------------------------------------------------------

struct DesignCdc::Elab {
	DesignCdc &dc;
	static const CombNode none = CombNode(-1);
	using Trace = ModuleSeq::Trace;
	// Index of the two analyses in every [2] below.
	enum { CLOCK = 0, RESET = 1 };

	// A net traced to the design's roots.
	struct GTrace {
		std::vector<uint32_t> roots;    // global root ids
		std::vector<uint32_t> dividers; // global ids of the dividing registers
		bool through_logic = false;
		bool through_loop = false;
	};

	// Per instance.
	struct Ctx {
		std::vector<int> children; // by index in seq->insts()
		std::map<std::pair<uint32_t, int>, GTrace> groots; // (local root, mode) -> design level
		std::set<std::pair<uint32_t, int>> groots_busy;
		std::vector<DomainId> reg_domain[2];
		// What arrives on / leaves by each port bit: (set of domains, and
		// whether the value is an untouched copy of a launching register).
		std::unordered_map<BitId, std::pair<uint32_t, bool>> in_seed[2], out_seed[2];
		// The name, in the design, of a launching register behind each of
		// those port bits: a report inside this instance can then name it.
		std::unordered_map<BitId, std::string> in_label[2], out_label[2];
	};
	std::vector<Ctx> ctx;

	std::map<std::string, uint32_t> root_ids;
	std::set<uint32_t> clock_candidates; // global roots that are the only root of some clock
	std::map<std::vector<uint32_t>, DomainId> domain_ids[2];
	std::vector<std::vector<DomainId>> sets; // interned sets of domains; sets[0] is empty
	std::map<std::vector<DomainId>, uint32_t> set_ids;
	std::unordered_map<uint64_t, uint32_t> union_memo;

	// Per reset domain: some other reset domain is not reset along with it.
	std::vector<bool> partial_reset;
	// Report every reset crossing into a flop with no asynchronous reset.
	bool all_unreset = false;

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
	uint32_t global_root(const std::string &name)
	{
		auto it = root_ids.find(name);
		if (it != root_ids.end())
			return it->second;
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
		return global_root(qualified(ci, bit_name(best)));
	}

	static void merge(GTrace &into, const GTrace &from)
	{
		add_all(into.roots, from.roots);
		add_all(into.dividers, from.dividers);
		into.through_logic = into.through_logic || from.through_logic;
		into.through_loop = into.through_loop || from.through_loop;
	}

	// One local root of an instance at design level: up through the port
	// connections of the instance above, down into the instances below.
	const GTrace &groot(uint32_t ci, uint32_t local, Trace mode)
	{
		static const GTrace empty;
		auto key = std::make_pair(local, int(mode));
		auto memo = ctx[ci].groots.find(key);
		if (memo != ctx[ci].groots.end())
			return memo->second;
		if (!ctx[ci].groots_busy.insert(key).second)
			return empty;
		const Instance inst = dc.instances_[ci];
		const ModuleSeq::LocalRoot r = inst.seq->root(local);
		GTrace result;
		if (r.kind == ModuleSeq::LocalRoot::Internal) {
			result.roots = {named_root(ci, r.bit)};
		} else if (r.kind == ModuleSeq::LocalRoot::Register) {
			result.dividers = {named_root(ci, r.bit)};
		} else if (r.kind == ModuleSeq::LocalRoot::Child) {
			int child = ctx[ci].children[r.inst];
			if (child >= 0)
				result = groot(uint32_t(child), r.child_root, mode);
		} else if (inst.parent < 0) {
			result.roots = {global_root(qualified(ci, bit_name(inst.seq->graph().sigbit(r.bit))))};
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
			if (!connected) // a pin left open
				result.roots = {global_root(qualified(ci, bit_name(port_bit)))};
		}
		ctx[ci].groots_busy.erase(key);
		return ctx[ci].groots[key] = result;
	}

	// A net of an instance, traced to the design's roots.
	GTrace gtrace(uint32_t ci, CombNode net, Trace mode)
	{
		GTrace result;
		if (net == none)
			return result;
		const ModuleSeq::Traced &local = dc.instances_[ci].seq->trace(net, mode);
		result.through_logic = local.through_logic;
		result.through_loop = local.through_loop;
		for (uint32_t root : local.roots)
			merge(result, groot(ci, root, mode));
		for (uint32_t divider : local.dividers)
			merge(result, groot(ci, divider, mode));
		return result;
	}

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

	DomainId clock_domain(uint32_t ci, CombNode clock) { return domain_of(CLOCK, gtrace(ci, clock, Trace::Clock).roots); }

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
				std::vector<uint32_t> roots = gtrace(ci, clock, Trace::Clock).roots;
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
		for (uint32_t ci = 0; ci < ctx.size(); ci++) {
			const ModuleSeq *seq = dc.instances_[ci].seq;
			ctx[ci].reg_domain[CLOCK].resize(seq->regs().size());
			ctx[ci].reg_domain[RESET].resize(seq->regs().size());
			for (size_t r = 0; r < seq->regs().size(); r++) {
				const ModuleSeq::Reg &reg = seq->regs()[r];
				dc.register_bits_++;
				GTrace clock = gtrace(ci, reg.clock, Trace::Clock);
				DomainId domain = domain_of(CLOCK, clock.roots);
				ctx[ci].reg_domain[CLOCK][r] = domain;
				if (domain == kNoDomain) {
					dc.unknown_clock_bits_++;
				} else {
					DomainInfo &info = dc.domains_[CLOCK][domain];
					info.bits++;
					if (!clock.dividers.empty())
						info.divided_bits++;
					else if (clock.through_logic)
						info.gated_bits++;
					if (clock.through_loop)
						info.loop_bits++;
					for (uint32_t divider : clock.dividers)
						info.dividers.insert(dc.root_names_[divider]);
				}
				DomainId rdomain = reset_domain(ci, reg);
				ctx[ci].reg_domain[RESET][r] = rdomain;
				if (rdomain == kNoDomain)
					dc.no_async_reset_bits_++;
				else
					dc.domains_[RESET][rdomain].bits++;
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

	struct Launch {
		std::vector<uint32_t> set; // per node: index into sets
		std::vector<bool> point;   // the node is the untouched output of a launching register
		// A name to report instead of the node's own: "memory mem" for read
		// data, the design-level name of a register in another instance.
		std::unordered_map<CombNode, std::string> label;
	};

	// The launch domains of every node of one instance, for clocks or for
	// resets.  Without `with_inputs` only what is launched inside the
	// instance and below it is counted: that is what the instance
	// contributes to its outputs.
	Launch propagate(uint32_t ci, int which, bool with_inputs)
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

		for (size_t r = 0; r < seq->regs().size(); r++)
			seed_domain(CombNode(g.net(seq->regs()[r].q)), ctx[ci].reg_domain[which][r]);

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
					l.label[net] = label;
					if (read.clock != none) {
						seed_domain(net, clock_domain(ci, read.clock));
						continue;
					}
					auto writers = seq->mem_write_clocks().find(read.memid);
					if (writers != seq->mem_write_clocks().end())
						for (CombNode clock : writers->second)
							seed_domain(net, clock_domain(ci, clock));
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

		while (!work.empty()) {
			CombNode n = work.back();
			work.pop_back();
			for (auto &arc : cg.out(n)) {
				uint32_t merged = set_union(l.set[arc.to], l.set[n]);
				if (merged != l.set[arc.to]) {
					l.set[arc.to] = merged;
					work.push_back(arc.to);
				}
			}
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
	void summarize_outputs(uint32_t ci, int which)
	{
		const ModuleSeq *seq = dc.instances_[ci].seq;
		const ModuleGraph &g = seq->graph();
		Launch l = propagate(ci, which, false);
		for (auto wire : g.wires()) {
			if (!wire->port_output)
				continue;
			for (int k = 0; k < wire->width; k++) {
				BitId bit = g.wire_base(wire) + k;
				CombNode net = CombNode(g.net(bit));
				if (l.set[net] == 0)
					continue;
				ctx[ci].out_seed[which][bit] = {l.set[net], is_pure(seq, l, net)};
				ctx[ci].out_label[which][bit] = design_name(ci, find_source(seq, l, which, net, kNoDomain));
			}
		}
	}

	// A source name found inside an instance, as it reads from anywhere in
	// the design: `u_a.q`, `memory u_a.mem`.  A name that already came from
	// another instance is left as it is.
	std::string design_name(uint32_t ci, const std::pair<std::string, bool> &source) const
	{
		if (source.first.empty() || source.second)
			return source.first;
		if (source.first.rfind("memory ", 0) == 0)
			return "memory " + qualified(ci, source.first.substr(7));
		return qualified(ci, source.first);
	}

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
			   std::string &why) const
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

	// The output of a first synchronizer stage must feed a second flop of the
	// same domain and nothing else.
	bool has_second_stage(uint32_t ci, int which, uint32_t reg_index, std::string &why) const
	{
		const ModuleSeq *seq = dc.instances_[ci].seq;
		const ModuleGraph &g = seq->graph();
		const CombGraph &cg = seq->comb();
		const ModuleSeq::Reg &reg = seq->regs()[reg_index];
		CombNode q = CombNode(g.net(reg.q));
		std::set<CombNode> seen = {q};
		std::vector<CombNode> stack = {q};
		bool found = false;
		while (!stack.empty()) {
			CombNode n = stack.back();
			stack.pop_back();
			if (const std::vector<uint32_t> *captures = seq->regs_capturing(n))
				for (uint32_t other : *captures) {
					if (other == reg_index)
						continue;
					// The next stage must be in the same clock AND the same
					// reset domain as this one.
					if (ctx[ci].reg_domain[CLOCK][other] != ctx[ci].reg_domain[CLOCK][reg_index]) {
						why = "its output is captured in another clock domain";
						return false;
					}
					if (which == RESET && ctx[ci].reg_domain[RESET][other] != ctx[ci].reg_domain[RESET][reg_index]) {
						why = "its output is captured in another reset domain";
						return false;
					}
					if (seq->regs()[other].d != n) {
						why = "its output is used as an enable or reset";
						return false;
					}
					found = true;
				}
			for (BitId bit : g.net_bits(NetId(n)))
				for (auto &pin : g.readers(bit)) {
					const Node &node = g.node(pin.node);
					if (node.kind == NodeKind::ModulePort) {
						why = "its output leaves the module";
						return false;
					}
					if (node.kind == NodeKind::Cell && !node.cell->is_builtin_ff()) {
						why = g.module()->design->module(node.cell->type) ? "its output enters an instance" : "its output is used by logic";
						return false;
					}
					if (pin.role == PinRole::ProcSync || pin.role == PinRole::ProcMemWrite) {
						why = "its output is used as a clock or by a memory write";
						return false;
					}
				}
			for (auto &arc : cg.out(n)) {
				if (!arc.copy) {
					why = "its output is used by logic";
					return false;
				}
				if (seen.insert(arc.to).second)
					stack.push_back(arc.to);
			}
		}
		if (!found)
			why = "there is no second flop after it";
		return found;
	}

	// A launching register or memory that reaches `start`, for the report,
	// and whether the name is already a design-level one (it came from
	// another instance).  Every domain is foreign to kNoDomain.
	std::pair<std::string, bool> find_source(const ModuleSeq *seq, const Launch &l, int which, CombNode start, DomainId to) const
	{
		const ModuleGraph &g = seq->graph();
		const CombGraph &cg = seq->comb();
		std::set<CombNode> seen = {start};
		std::vector<CombNode> stack = {start};
		while (!stack.empty()) {
			CombNode n = stack.back();
			stack.pop_back();
			// A launch point, or a net another instance already named the
			// source of (its value went through logic on the way).
			if (cg.is_net(n) && (l.point[n] || l.label.count(n)) && carries_foreign(l, which, n, to)) {
				auto label = l.label.find(n);
				if (label != l.label.end())
					return {label->second, label->second.rfind("memory ", 0) != 0 || is_port_net(g, n)};
				RTLIL::SigBit best;
				for (BitId bit : g.net_bits(NetId(n))) {
					RTLIL::SigBit sig = g.sigbit(bit);
					if (best.wire == nullptr || (sig.wire->name.isPublic() && !best.wire->name.isPublic()))
						best = sig;
				}
				return {best.wire->name.unescape(), false};
			}
			for (auto &arc : cg.in(n))
				if (carries_foreign(l, which, arc.to, to) && seen.insert(arc.to).second)
					stack.push_back(arc.to);
		}
		return {"", false};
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

	void add_crossing(CdcCrossing crossing)
	{
		const ModuleGraph *graph = &dc.instances_[crossing.instance].seq->graph();
		dc.by_module_[graph].push_back(uint32_t(dc.crossings_.size()));
		dc.crossings_.push_back(std::move(crossing));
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
			auto is_clock_crossing = [&](CombNode node) { return reset && carries_foreign(clocks, CLOCK, node, clock); };
			for (CombNode control : reg.controls)
				if (control != none && carries_foreign(l, which, control, to) && !is_clock_crossing(control))
					add_crossing({CdcCrossing::Logic, reset, ci, reg.q, foreign_domains(l, which, control, to), to,
						      find_source(seq, l, which, control, to).first, "it is used as an enable or reset"});
			if (reg.d == none || !carries_foreign(l, which, reg.d, to) || is_clock_crossing(reg.d))
				continue;
			CombNode source = none;
			std::string why;
			if (!direct_source(seq, l, which, reg.d, CombNode(g.net(reg.q)), to, source, why)) {
				add_crossing({CdcCrossing::Logic, reset, ci, reg.q, foreign_domains(l, which, reg.d, to), to,
					      find_source(seq, l, which, reg.d, to).first, why});
				continue;
			}
			if (!has_second_stage(ci, which, r, why))
				add_crossing({CdcCrossing::SingleFlop, reset, ci, reg.q, foreign_domains(l, which, reg.d, to), to,
					      find_source(seq, l, which, source, to).first, why});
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
					add_crossing({CdcCrossing::Memory, false, ci, g.bit_id(bit), from, to, label, ""});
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
					ctx[child].in_label[which][base + k] = design_name(ci, find_source(seq, l, which, net, kNoDomain));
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
			add_instance(top, -1, 0, tops.size() > 1 ? top->graph().module()->name.unescape() : "", false);
		assign_domains();
	}

	// Find the clock (`cdc`) and reset (`rdc`) domain crossings.
	void cross(bool want_cdc, bool want_rdc, bool every_unreset_flop)
	{
		all_unreset = every_unreset_flop;
		find_partial_resets();
		bool want[2] = {want_cdc || want_rdc, want_rdc}; // the reset analysis needs the clock launch
		// An instance comes after the one above it, so walking backwards
		// handles every instance before the one that contains it.
		for (int which = 0; which < 2; which++)
			if (want[which])
				for (uint32_t ci = uint32_t(ctx.size()); ci-- > 0;)
					summarize_outputs(ci, which);
		for (uint32_t ci = 0; ci < ctx.size(); ci++) {
			Launch clocks = propagate(ci, CLOCK, true);
			if (want_cdc && !dc.instances_[ci].trusted)
				find_crossings(ci, CLOCK, clocks, clocks);
			seed_children(ci, CLOCK, clocks);
			if (!want_rdc)
				continue;
			Launch resets = propagate(ci, RESET, true);
			if (!dc.instances_[ci].trusted)
				find_crossings(ci, RESET, resets, clocks);
			seed_children(ci, RESET, resets);
		}
	}
};

DesignCdc::DesignCdc(const DesignGraph &design, const DesignSeq &seq) : elab_(std::make_unique<Elab>(*this)) { elab_->trace(design, seq); }

DesignCdc::~DesignCdc() = default;

void DesignCdc::find_crossings(bool cdc, bool rdc, bool every_unreset_flop) { elab_->cross(cdc, rdc, every_unreset_flop); }

const std::vector<uint32_t> &DesignCdc::crossings_in(const ModuleGraph *graph) const
{
	auto it = by_module_.find(graph);
	return it == by_module_.end() ? none_ : it->second;
}

std::string DesignCdc::domain_name(DomainId id, bool reset) const
{
	if (id == kNoDomain)
		return reset ? "no asynchronous reset" : "?";
	const std::vector<uint32_t> &roots = domains_[reset][id].roots;
	if (roots.size() == 1)
		return root_names_[roots[0]];
	std::string text = "{";
	for (size_t i = 0; i < roots.size(); i++)
		text += (i ? ", " : "") + root_names_[roots[i]];
	return text + "}";
}

} // namespace checkrtl
YOSYS_NAMESPACE_END
