// checkrtl: clock-domain analysis.  See clock_domains.h.

#include "clock_domains.h"

#include <algorithm>
#include <fstream>
#include <set>
#include <sstream>

#include "kernel/ff.h"
#include "libs/json11/json11.hpp"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

// ---------------------------------------------------------------------------
// Synchronizer modules
// ---------------------------------------------------------------------------

// `$paramod\name\W=8` and `$paramod$<hash>\name` -> `name`.
static std::string module_base_name(const RTLIL::Module *module)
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
// One module
// ---------------------------------------------------------------------------

struct ModuleClocks::Builder {
	ModuleClocks &mc;
	const ModuleGraph &g;
	const CombGraph &cg;
	const DesignGraph &design;
	const DesignClocks &children;
	const SyncModules &sync_modules;

	static const CombNode none = CombNode(-1);

	// The clock of each register bit, as a net (none when unknown).
	std::vector<CombNode> reg_clock;
	// Registers by the net of their output, and by what they capture.
	std::unordered_map<CombNode, std::vector<uint32_t>> regs_by_q, regs_by_d;
	// Child instances whose clocks are known.
	struct ChildInst {
		RTLIL::Cell *cell;
		const ModuleClocks *clocks;
		bool is_sync;
	};
	std::vector<ChildInst> insts;
	// Nets driven by a child output that carries the child's own domains.
	std::unordered_map<CombNode, std::vector<std::pair<uint32_t, DomainId>>> child_seeds; // net -> (inst, child domain)

	// Memories: the clocks that write each one, and its read ports.
	std::map<std::string, std::vector<CombNode>> mem_write_clocks; // by memory id
	struct MemRead {
		RTLIL::Cell *cell;
		std::string memid;
		CombNode clock; // none for an asynchronous read port
	};
	std::vector<MemRead> mem_reads;

	std::map<std::tuple<int, BitId, RTLIL::Cell *, std::string>, uint32_t> root_ids;
	std::unordered_map<CombNode, std::vector<uint32_t>> raw_memo;
	std::set<CombNode> raw_in_progress;
	std::map<std::pair<uint32_t, DomainId>, std::vector<uint32_t>> child_raw_memo;
	std::set<uint32_t> clock_candidates; // roots that are the only root of some clock
	std::map<std::vector<uint32_t>, DomainId> domain_ids;
	std::map<std::vector<DomainId>, uint32_t> set_ids;
	std::unordered_map<uint64_t, uint32_t> union_memo;

	Builder(ModuleClocks &mc, const DesignGraph &design, const DesignClocks &children, const SyncModules &sync_modules)
		: mc(mc), g(mc.graph_), cg(mc.comb_), design(design), children(children), sync_modules(sync_modules)
	{
	}

	CombNode net_of(const RTLIL::SigBit &bit) const { return bit.wire ? CombNode(g.net(g.bit_id(bit))) : none; }

	// ------------------------------------------------------------ registers
	void add_reg(const RTLIL::SigBit &q, const RTLIL::SigBit &d, CombNode clock, std::vector<CombNode> controls = {})
	{
		if (q.wire == nullptr)
			return;
		uint32_t index = uint32_t(mc.regs_.size());
		mc.regs_.push_back(RegBit{g.bit_id(q), net_of(d), std::move(controls), kNoDomain});
		reg_clock.push_back(clock);
		regs_by_q[net_of(q)].push_back(index);
		if (mc.regs_.back().d != none)
			regs_by_d[mc.regs_.back().d].push_back(index);
		for (CombNode control : mc.regs_.back().controls)
			if (control != none)
				regs_by_d[control].push_back(index);
	}

	void find_registers()
	{
		for (auto &it : g.module()->processes) {
			RTLIL::Process *proc = it.second;
			ProcessTiming timing = process_timing(g, proc);
			if (!timing.clocked)
				continue;
			CombNode clock = timing.clock_known ? net_of(timing.clock) : none;
			// Every edge rule of a flop lists the same updates: take the first.
			for (auto sync : proc->syncs) {
				if (sync->type != RTLIL::SyncType::STp && sync->type != RTLIL::SyncType::STn && sync->type != RTLIL::SyncType::STe)
					continue;
				for (auto &action : sync->actions) {
					int width = std::min(action.first.size(), action.second.size());
					for (int k = 0; k < width; k++)
						add_reg(action.first[k], action.second[k], clock);
				}
				break;
			}
		}
		for (auto cell : g.module()->cells()) {
			if (!cell->is_builtin_ff())
				continue;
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
			for (int k = 0; k < ff.sig_q.size() && k < ff.sig_d.size(); k++)
				add_reg(ff.sig_q[k], ff.sig_d[k], net_of(ff.sig_clk[0]), controls);
		}
	}

	void find_memories()
	{
		for (auto &it : g.module()->processes) {
			RTLIL::Process *proc = it.second;
			ProcessTiming timing = process_timing(g, proc);
			if (!timing.clocked || !timing.clock_known)
				continue;
			for (auto sync : proc->syncs)
				for (auto &memwr : sync->mem_write_actions)
					mem_write_clocks[g.module()->twines().str(memwr.memid)].push_back(net_of(timing.clock));
		}
		for (auto cell : g.module()->cells()) {
			bool is_write = cell->type.in(ID($memwr), ID($memwr_v2));
			bool is_read = cell->type.in(ID($memrd), ID($memrd_v2));
			if (!is_write && !is_read)
				continue;
			std::string memid = cell->getParam(ID::MEMID).decode_string();
			bool clocked = cell->getParam(ID::CLK_ENABLE).as_bool() && cell->getPort(ID::CLK).size() == 1;
			CombNode clock = clocked ? net_of(cell->getPort(ID::CLK)[0]) : none;
			if (is_write) {
				if (clock != none)
					mem_write_clocks[memid].push_back(clock);
			} else {
				mem_reads.push_back({cell, memid, clock});
			}
		}
	}

	void find_instances()
	{
		for (auto cell : g.module()->cells()) {
			RTLIL::Module *type = design.design()->module(cell->type);
			if (type == nullptr)
				continue;
			const ModuleClocks *clocks = children.of(design.graph(type));
			if (clocks == nullptr)
				continue;
			uint32_t index = uint32_t(insts.size());
			insts.push_back({cell, clocks, sync_modules.matches(type)});
			for (auto &conn : cell->connections()) {
				RTLIL::Wire *port = type->wire(conn.first);
				if (port == nullptr || !port->port_output)
					continue;
				BitId base = clocks->graph().wire_base(port);
				for (int i = 0; i < conn.second.size() && i < port->width; i++) {
					CombNode net = net_of(conn.second[i]);
					if (net == none)
						continue;
					for (DomainId domain : clocks->output_domains(base + i))
						child_seeds[net].push_back({index, domain});
				}
			}
		}
	}

	// ------------------------------------------------------------- roots
	uint32_t root_id(Root::Kind kind, BitId bit, RTLIL::Cell *cell, const std::string &child_name)
	{
		auto key = std::make_tuple(int(kind), bit, cell, child_name);
		auto it = root_ids.find(key);
		if (it != root_ids.end())
			return it->second;
		mc.roots_.push_back(Root{kind, bit, cell, child_name});
		return root_ids[key] = uint32_t(mc.roots_.size() - 1);
	}

	static void add_all(std::vector<uint32_t> &into, const std::vector<uint32_t> &from)
	{
		into.insert(into.end(), from.begin(), from.end());
		std::sort(into.begin(), into.end());
		into.erase(std::unique(into.begin(), into.end()), into.end());
	}

	// The roots of one domain of a child instance, in this module's terms.
	const std::vector<uint32_t> &child_raw_roots(uint32_t inst, DomainId domain)
	{
		auto key = std::make_pair(inst, domain);
		auto it = child_raw_memo.find(key);
		if (it != child_raw_memo.end())
			return it->second;
		std::vector<uint32_t> result;
		const ChildInst &ci = insts[inst];
		for (uint32_t child_root : ci.clocks->domain_roots(domain)) {
			const Root &r = ci.clocks->root(child_root);
			bool mapped = false;
			if (r.kind == Root::Port) {
				// A clock input of the child: follow what is connected to it.
				RTLIL::SigBit port_bit = ci.clocks->graph().sigbit(r.bit);
				if (ci.cell->hasPort(port_bit.wire->name)) {
					const RTLIL::SigSpec &actual = ci.cell->getPort(port_bit.wire->name);
					if (port_bit.offset < actual.size() && actual[port_bit.offset].wire != nullptr) {
						add_all(result, raw_roots(net_of(actual[port_bit.offset])));
						mapped = true;
					}
				}
			}
			if (!mapped) // a clock that starts inside the instance, or an unconnected clock pin
				add_all(result, {root_id(Root::Child, 0, ci.cell, ci.clocks->root_name(child_root))});
		}
		return child_raw_memo[key] = result;
	}

	// Every root a clock net comes from: walk back through combinational
	// logic; at a register output continue from that register's clock.
	const std::vector<uint32_t> &raw_roots(CombNode start)
	{
		auto memo = raw_memo.find(start);
		if (memo != raw_memo.end())
			return memo->second;
		static const std::vector<uint32_t> empty;
		if (!raw_in_progress.insert(start).second)
			return empty; // a clock that depends on itself: no new root on this path
		std::vector<uint32_t> result;
		std::set<CombNode> seen = {start};
		std::vector<CombNode> stack = {start};
		while (!stack.empty()) {
			CombNode n = stack.back();
			stack.pop_back();
			if (cg.is_net(n)) {
				auto q = regs_by_q.find(n);
				if (q != regs_by_q.end()) {
					// A divided / generated clock: synchronous to its source.
					for (uint32_t reg : q->second)
						if (reg_clock[reg] != none)
							add_all(result, raw_roots(reg_clock[reg]));
					continue;
				}
				auto seed = child_seeds.find(n);
				if (seed != child_seeds.end())
					for (auto &s : seed->second)
						add_all(result, child_raw_roots(s.first, s.second));
			}
			Range<CombGraph::Arc> preds = cg.in(n);
			if (preds.empty()) {
				if (!cg.is_net(n) || child_seeds.count(n))
					continue;
				// Where the walk ends: a module input, or something with no
				// combinational source (an undriven net, a black box output).
				BitId input = BitId(-1), first = g.net_bits(NetId(n))[0];
				for (BitId bit : g.net_bits(NetId(n)))
					for (auto &pin : g.drivers(bit))
						if (pin.role == PinRole::PortInput && input == BitId(-1))
							input = bit;
				bool constant = false;
				for (BitId bit : g.net_bits(NetId(n)))
					for (auto &pin : g.drivers(bit))
						constant = constant || pin.role == PinRole::ConnectConst;
				if (input != BitId(-1))
					add_all(result, {root_id(Root::Port, input, nullptr, "")});
				else if (!constant)
					add_all(result, {root_id(Root::Internal, first, nullptr, "")});
				continue;
			}
			for (auto &arc : preds)
				if (seen.insert(arc.to).second)
					stack.push_back(arc.to);
		}
		raw_in_progress.erase(start);
		return raw_memo[start] = result;
	}

	// A clock with several roots is usually one clock and its enables
	// (`clk & en`).  If exactly one of its roots clocks something on its own,
	// that root is the domain; otherwise (a clock mux) the whole set is.
	DomainId domain_of(std::vector<uint32_t> roots)
	{
		if (roots.empty())
			return kNoDomain;
		if (roots.size() > 1) {
			std::vector<uint32_t> clocks;
			for (uint32_t r : roots)
				if (clock_candidates.count(r))
					clocks.push_back(r);
			if (clocks.size() == 1)
				roots = clocks;
		}
		auto it = domain_ids.find(roots);
		if (it != domain_ids.end())
			return it->second;
		mc.domains_.push_back(roots);
		return domain_ids[roots] = DomainId(mc.domains_.size() - 1);
	}

	void assign_domains()
	{
		// First pass: every clock's roots, to learn which roots are clocks.
		for (size_t r = 0; r < mc.regs_.size(); r++)
			if (reg_clock[r] != none && raw_roots(reg_clock[r]).size() == 1)
				clock_candidates.insert(raw_roots(reg_clock[r])[0]);
		for (uint32_t i = 0; i < insts.size(); i++)
			for (DomainId d = 0; d < insts[i].clocks->num_domains(); d++)
				if (child_raw_roots(i, d).size() == 1)
					clock_candidates.insert(child_raw_roots(i, d)[0]);
		for (auto &it : mem_write_clocks)
			for (CombNode clock : it.second)
				if (clock != none && raw_roots(clock).size() == 1)
					clock_candidates.insert(raw_roots(clock)[0]);
		for (size_t r = 0; r < mc.regs_.size(); r++) {
			mc.regs_[r].domain = reg_clock[r] == none ? kNoDomain : domain_of(raw_roots(reg_clock[r]));
			if (mc.regs_[r].domain == kNoDomain)
				mc.unknown_clock_bits_++;
		}
	}

	DomainId child_domain(uint32_t inst, DomainId domain) { return domain_of(child_raw_roots(inst, domain)); }

	// ------------------------------------------------------ launch domains
	uint32_t set_id(std::vector<DomainId> set)
	{
		auto it = set_ids.find(set);
		if (it != set_ids.end())
			return it->second;
		mc.sets_.push_back(set);
		return set_ids[set] = uint32_t(mc.sets_.size() - 1);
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
		std::set_union(mc.sets_[a].begin(), mc.sets_[a].end(), mc.sets_[b].begin(), mc.sets_[b].end(), std::back_inserter(merged));
		return union_memo[key] = set_id(merged);
	}

	std::vector<bool> is_seed; // a register output, or a child output with a domain

	void propagate_launch_domains()
	{
		set_id({}); // sets_[0]
		mc.launch_.assign(cg.num_nodes(), 0);
		is_seed.assign(cg.num_nodes(), false);
		std::vector<CombNode> work;
		auto seed = [&](CombNode node, DomainId domain) {
			if (domain == kNoDomain)
				return;
			is_seed[node] = true;
			uint32_t merged = set_union(mc.launch_[node], set_id({domain}));
			if (merged != mc.launch_[node]) {
				mc.launch_[node] = merged;
				work.push_back(node);
			}
		};
		for (auto &reg : mc.regs_)
			seed(CombNode(g.net(reg.q)), reg.domain);
		for (auto &it : child_seeds)
			for (auto &s : it.second)
				seed(it.first, child_domain(s.first, s.second));
		// What a memory read port returns was stored by the write clock(s).
		for (auto &read : mem_reads) {
			std::vector<DomainId> written;
			auto writers = mem_write_clocks.find(read.memid);
			if (writers != mem_write_clocks.end())
				for (CombNode clock : writers->second)
					if (clock != none)
						written.push_back(domain_of(raw_roots(clock)));
			std::string label = "memory " + (read.memid.rfind("\\", 0) == 0 ? read.memid.substr(1) : read.memid);
			DomainId read_domain = read.clock == none ? kNoDomain : domain_of(raw_roots(read.clock));
			for (auto bit : read.cell->getPort(ID::DATA)) {
				CombNode net = net_of(bit);
				if (net == none)
					continue;
				mc.source_labels_[net] = label;
				if (read.clock == none) {
					for (DomainId domain : written)
						seed(net, domain);
					continue;
				}
				// A clocked read port registers the data in the read clock.
				seed(net, read_domain);
				std::vector<DomainId> foreign;
				for (DomainId domain : written)
					if (domain != kNoDomain && domain != read_domain && std::find(foreign.begin(), foreign.end(), domain) == foreign.end())
						foreign.push_back(domain);
				if (!foreign.empty() && read_domain != kNoDomain)
					mc.crossings_.push_back({CdcCrossing::Memory, g.bit_id(bit), foreign, read_domain, net, nullptr, RTLIL::IdString(), ""});
			}
		}
		while (!work.empty()) {
			CombNode n = work.back();
			work.pop_back();
			for (auto &arc : cg.out(n)) {
				uint32_t merged = set_union(mc.launch_[arc.to], mc.launch_[n]);
				if (merged != mc.launch_[arc.to]) {
					mc.launch_[arc.to] = merged;
					work.push_back(arc.to);
				}
			}
		}
	}

	// --------------------------------------------------------- synchronizers
	// Walk back from what a register captures, as long as the value arrives
	// unchanged from exactly one place.  Returns true, with the node reached,
	// when the walk ends on a launch point with nothing but wires in between.
	// `foreign(node)` says whether a node carries the signal being crossed.
	template <typename Foreign, typename Seed>
	bool direct_source(CombNode start, CombNode own_q, Foreign foreign, Seed seed, CombNode &source, std::string &why) const
	{
		CombNode cur = start;
		for (int steps = 0; steps < 256; steps++) {
			if (seed(cur)) {
				source = cur;
				return true;
			}
			CombNode next = none;
			int copies = 0;
			for (auto &arc : cg.in(cur)) {
				if (arc.to == own_q && arc.copy)
					continue; // the register keeping its own value
				if (!arc.copy) {
					if (cg.is_net(arc.to) || foreign(arc.to)) {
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
	bool has_second_stage(uint32_t reg_index, std::string &why) const
	{
		const RegBit &reg = mc.regs_[reg_index];
		CombNode q = CombNode(g.net(reg.q));
		std::set<CombNode> seen = {q};
		std::vector<CombNode> stack = {q};
		bool found = false;
		while (!stack.empty()) {
			CombNode n = stack.back();
			stack.pop_back();
			auto captures = regs_by_d.find(n);
			if (captures != regs_by_d.end())
				for (uint32_t other : captures->second) {
					if (other == reg_index)
						continue;
					const RegBit &next = mc.regs_[other];
					if (next.domain != reg.domain) {
						why = "its output is captured in another clock domain";
						return false;
					}
					if (next.d != n) {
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
						why = design.design()->module(node.cell->type) ? "its output enters an instance" : "its output is used by logic";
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

	// A launching register output that reaches `start`, for the report.
	CombNode find_source(CombNode start, DomainId to) const
	{
		std::set<CombNode> seen = {start};
		std::vector<CombNode> stack = {start};
		while (!stack.empty()) {
			CombNode n = stack.back();
			stack.pop_back();
			if (is_seed[n] && carries_foreign(n, to))
				return n;
			for (auto &arc : cg.in(n))
				if (carries_foreign(arc.to, to) && seen.insert(arc.to).second)
					stack.push_back(arc.to);
		}
		return none;
	}

	bool carries_foreign(CombNode node, DomainId to) const
	{
		for (DomainId d : mc.sets_[mc.launch_[node]])
			if (d != to)
				return true;
		return false;
	}

	std::vector<DomainId> foreign_domains(CombNode node, DomainId to) const
	{
		std::vector<DomainId> result;
		for (DomainId d : mc.sets_[mc.launch_[node]])
			if (d != to)
				result.push_back(d);
		return result;
	}

	// ------------------------------------------------------------ crossings
	void find_register_crossings()
	{
		for (uint32_t r = 0; r < mc.regs_.size(); r++) {
			const RegBit &reg = mc.regs_[r];
			if (reg.domain == kNoDomain)
				continue;
			CombNode q = CombNode(g.net(reg.q));
			auto foreign = [&](CombNode n) { return carries_foreign(n, reg.domain); };
			auto seed = [&](CombNode n) { return is_seed[n] && carries_foreign(n, reg.domain); };
			for (CombNode control : reg.controls)
				if (control != none && carries_foreign(control, reg.domain)) {
					mc.crossings_.push_back({CdcCrossing::Logic, reg.q, foreign_domains(control, reg.domain), reg.domain,
								 find_source(control, reg.domain), nullptr, RTLIL::IdString(),
								 "it is used as an enable or reset"});
				}
			if (reg.d == none || !carries_foreign(reg.d, reg.domain))
				continue;
			CombNode source = none;
			std::string why;
			if (!direct_source(reg.d, q, foreign, seed, source, why)) {
				mc.crossings_.push_back({CdcCrossing::Logic, reg.q, foreign_domains(reg.d, reg.domain), reg.domain,
							 find_source(reg.d, reg.domain), nullptr, RTLIL::IdString(), why});
				continue;
			}
			if (!has_second_stage(r, why))
				mc.crossings_.push_back({CdcCrossing::SingleFlop, reg.q, foreign_domains(reg.d, reg.domain), reg.domain, source,
							 nullptr, RTLIL::IdString(), why});
		}
	}

	void find_instance_crossings()
	{
		for (uint32_t i = 0; i < insts.size(); i++) {
			const ChildInst &ci = insts[i];
			if (ci.is_sync)
				continue; // trusted to synchronize whatever enters it
			const ModuleGraph &cgraph = ci.clocks->graph();
			for (auto &conn : ci.cell->connections()) {
				RTLIL::Wire *port = cgraph.module()->wire(conn.first);
				if (port == nullptr || !port->port_input)
					continue;
				BitId base = cgraph.wire_base(port);
				for (int k = 0; k < conn.second.size() && k < port->width; k++) {
					CombNode net = net_of(conn.second[k]);
					if (net == none || mc.launch_[net] == 0)
						continue;
					for (auto &capture : ci.clocks->input_captures(base + k)) {
						if (capture.synchronized)
							continue;
						DomainId to = child_domain(i, capture.domain);
						if (to == kNoDomain || !carries_foreign(net, to))
							continue;
						mc.crossings_.push_back({CdcCrossing::InstanceInput, g.bit_id(conn.second[k]), foreign_domains(net, to), to,
									 find_source(net, to), ci.cell, conn.first, ""});
					}
				}
			}
		}
	}

	// ------------------------------------------------- summary for parents
	// For each input bit: the domains that capture it, and whether each of
	// those captures is a legal synchronizer when the input is the crossing
	// signal.
	void summarize_inputs()
	{
		size_t input_bits = 0;
		for (auto wire : g.wires())
			if (wire->port_input)
				input_bits += wire->width;
		if (double(input_bits) * double(cg.num_arcs() + 1) > 2e8)
			return; // too costly: a parent then sees no capture inside this module
		std::vector<uint32_t> reach(cg.num_nodes(), 0);
		uint32_t stamp = 0;
		std::vector<CombNode> stack;
		for (auto wire : g.wires()) {
			if (!wire->port_input)
				continue;
			for (int k = 0; k < wire->width; k++) {
				BitId bit = g.wire_base(wire) + k;
				CombNode start = CombNode(g.net(bit));
				stamp++;
				stack.assign(1, start);
				reach[start] = stamp;
				std::map<DomainId, bool> captures; // domain -> all synchronized
				auto note = [&](DomainId domain, bool ok) {
					if (domain == kNoDomain)
						return;
					auto it = captures.find(domain);
					if (it == captures.end())
						captures[domain] = ok;
					else
						it->second = it->second && ok;
				};
				auto foreign = [&](CombNode n) { return reach[n] == stamp; };
				auto seed = [&](CombNode n) { return n == start; };
				while (!stack.empty()) {
					CombNode n = stack.back();
					stack.pop_back();
					auto regs = regs_by_d.find(n);
					if (regs != regs_by_d.end())
						for (uint32_t r : regs->second) {
							const RegBit &reg = mc.regs_[r];
							CombNode source = none;
							std::string why;
							bool ok = reg.d == n && direct_source(reg.d, CombNode(g.net(reg.q)), foreign, seed, source, why) &&
								  has_second_stage(r, why);
							note(reg.domain, ok);
						}
					for (auto &arc : cg.out(n))
						if (reach[arc.to] != stamp) {
							reach[arc.to] = stamp;
							stack.push_back(arc.to);
						}
				}
				// The input may also go straight into an instance below.
				for (uint32_t i = 0; i < insts.size(); i++) {
					const ChildInst &ci = insts[i];
					const ModuleGraph &cgraph = ci.clocks->graph();
					for (auto &conn : ci.cell->connections()) {
						RTLIL::Wire *port = cgraph.module()->wire(conn.first);
						if (port == nullptr || !port->port_input)
							continue;
						for (int j = 0; j < conn.second.size() && j < port->width; j++) {
							CombNode net = net_of(conn.second[j]);
							if (net == none || reach[net] != stamp)
								continue;
							CombNode source = none;
							std::string why;
							bool direct = direct_source(net, none, foreign, seed, source, why);
							for (auto &capture : ci.clocks->input_captures(cgraph.wire_base(port) + j))
								note(child_domain(i, capture.domain), ci.is_sync || (direct && capture.synchronized));
						}
					}
				}
				if (!captures.empty()) {
					std::vector<InputCapture> &list = mc.input_captures_[bit];
					for (auto &it : captures)
						list.push_back({it.first, it.second});
				}
			}
		}
	}
};

ModuleClocks::ModuleClocks(const ModuleGraph &graph, const CombGraph &comb, const DesignGraph &design, const DesignClocks &children,
			   const SyncModules &sync_modules)
	: graph_(graph), comb_(comb)
{
	Builder builder(*this, design, children, sync_modules);
	builder.find_registers();
	builder.find_memories();
	builder.find_instances();
	builder.assign_domains();
	builder.propagate_launch_domains();
	builder.find_register_crossings();
	builder.find_instance_crossings();
	builder.summarize_inputs();
}

std::string ModuleClocks::root_name(uint32_t id) const
{
	const Root &r = roots_[id];
	if (r.kind == Root::Child)
		return r.cell->name.unescape() + "/" + r.child_name;
	// Prefer a name the designer wrote among the names of the net.
	RTLIL::SigBit best = graph_.sigbit(r.bit);
	for (BitId bit : graph_.net_bits(graph_.net(r.bit))) {
		RTLIL::SigBit sig = graph_.sigbit(bit);
		if (sig.wire->name.isPublic() && !best.wire->name.isPublic())
			best = sig;
	}
	std::string name = log_signal(best);
	return name.rfind("\\", 0) == 0 ? name.substr(1) : name;
}

std::string ModuleClocks::domain_name(DomainId domain) const
{
	if (domain == kNoDomain)
		return "?";
	const std::vector<uint32_t> &roots = domains_[domain];
	if (roots.size() == 1)
		return root_name(roots[0]);
	std::string text = "{";
	for (size_t i = 0; i < roots.size(); i++)
		text += (i ? ", " : "") + root_name(roots[i]);
	return text + "}";
}

const std::vector<DomainId> &ModuleClocks::output_domains(BitId output_bit) const { return sets_[launch_[graph_.net(output_bit)]]; }

const std::vector<InputCapture> &ModuleClocks::input_captures(BitId input_bit) const
{
	auto it = input_captures_.find(input_bit);
	return it == input_captures_.end() ? no_captures_ : it->second;
}

DesignClocks::DesignClocks(const DesignGraph &design, const DesignCombGraph &comb, const SyncModules &sync_modules)
{
	for (auto graph : design.bottom_up())
		if (const CombGraph *cg = comb.of(graph))
			clocks_[graph] = std::make_unique<ModuleClocks>(*graph, *cg, design, *this, sync_modules);
}

const ModuleClocks *DesignClocks::of(const ModuleGraph *graph) const
{
	auto it = clocks_.find(graph);
	return it == clocks_.end() ? nullptr : it->second.get();
}

} // namespace checkrtl
YOSYS_NAMESPACE_END
