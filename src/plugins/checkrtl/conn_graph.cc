// checkrtl: construction of the connectivity graph.  See conn_graph.h.

#include "conn_graph.h"

#include <algorithm>
#include <mutex>

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

const char *pin_role_name(PinRole role)
{
	switch (role) {
	case PinRole::PortInput: return "module input";
	case PinRole::CellOutput: return "cell output";
	case PinRole::CellUnknown: return "cell port of unknown direction";
	case PinRole::CellInout: return "cell inout";
	case PinRole::ConnectConst: return "constant";
	case PinRole::ProcAssignLhs: return "process assignment target";
	case PinRole::PortOutput: return "module output";
	case PinRole::CellInput: return "cell input";
	case PinRole::ProcAssignRhs: return "process assignment value";
	case PinRole::ProcSwitch: return "process switch signal";
	case PinRole::ProcCompare: return "process case value";
	case PinRole::ProcSync: return "process sync signal";
	case PinRole::ProcMemWrite: return "process memory write";
	}
	return "?";
}

// Collects (bit, pin) pairs while walking the module, then packs them into the
// compressed arrays.  Lives only for the duration of the constructor.
struct ModuleGraph::Builder {
	ModuleGraph &g;
	std::vector<std::pair<BitId, Pin>> drivers, readers;
	std::vector<std::pair<BitId, AliasEdge>> aliases;
	std::vector<std::pair<BitId, BitId>> copies; // (destination, source)

	explicit Builder(ModuleGraph &g) : g(g) {}

	NodeId add_node(const Node &node)
	{
		g.nodes_.push_back(node);
		return NodeId(g.nodes_.size() - 1);
	}

	// Attach every wire bit of `sig` to `node`.  Constant bits have no BitId:
	// a constant is neither undriven nor a wire somebody could forget to use.
	void attach(std::vector<std::pair<BitId, Pin>> &side, const RTLIL::SigSpec &sig, NodeId node, PinRole role,
		    RTLIL::IdString port = RTLIL::IdString())
	{
		int offset = 0;
		for (auto &chunk : sig.chunks()) {
			if (chunk.wire != nullptr) {
				BitId base = g.wire_base_.at(chunk.wire) + chunk.offset;
				for (int i = 0; i < chunk.width; i++)
					side.push_back({base + i, Pin{node, role, port, offset + i}});
			}
			offset += chunk.width;
		}
	}

	void drive(const RTLIL::SigSpec &sig, NodeId node, PinRole role, RTLIL::IdString port = RTLIL::IdString())
	{
		attach(drivers, sig, node, role, port);
	}

	void read(const RTLIL::SigSpec &sig, NodeId node, PinRole role, RTLIL::IdString port = RTLIL::IdString())
	{
		attach(readers, sig, node, role, port);
	}

	void add_wires()
	{
		for (auto wire : g.module_->wires())
			g.wires_.push_back(wire);
		// Ports first (in port order), then by name: a stable order makes the
		// reports reproducible from run to run.
		std::sort(g.wires_.begin(), g.wires_.end(), [](const RTLIL::Wire *a, const RTLIL::Wire *b) {
			int pa = a->port_id > 0 ? a->port_id : INT_MAX;
			int pb = b->port_id > 0 ? b->port_id : INT_MAX;
			if (pa != pb)
				return pa < pb;
			return a->name.str() < b->name.str();
		});
		for (size_t w = 0; w < g.wires_.size(); w++) {
			g.wire_base_[g.wires_[w]] = BitId(g.bit_wire_.size());
			g.bit_wire_.insert(g.bit_wire_.end(), g.wires_[w]->width, uint32_t(w));
		}
		g.has_init_.assign(g.bit_wire_.size(), false);
		for (auto wire : g.wires_) {
			auto it = wire->attributes.find(ID::init);
			if (it == wire->attributes.end())
				continue;
			BitId base = g.wire_base_.at(wire);
			for (int i = 0; i < GetSize(it->second) && i < wire->width; i++)
				if (it->second[i] == RTLIL::State::S0 || it->second[i] == RTLIL::State::S1)
					g.has_init_[base + i] = true;
		}
	}

	void mark_init(const RTLIL::SigSpec &sig)
	{
		for (auto &chunk : sig.chunks())
			if (chunk.wire != nullptr) {
				BitId base = g.wire_base_.at(chunk.wire) + chunk.offset;
				for (int i = 0; i < chunk.width; i++)
					g.has_init_[base + i] = true;
			}
	}

	void add_ports()
	{
		for (auto wire : g.wires_) {
			if (!wire->port_input && !wire->port_output)
				continue;
			Node node{NodeKind::ModulePort, {}};
			node.port = wire;
			NodeId id = add_node(node);
			if (wire->port_input)
				drive(wire, id, PinRole::PortInput);
			if (wire->port_output)
				read(wire, id, PinRole::PortOutput);
		}
	}

	void add_cells()
	{
		for (auto cell : g.module_->cells()) {
			Node node{NodeKind::Cell, {}};
			node.cell = cell;
			NodeId id = add_node(node);
			for (auto &conn : cell->connections()) {
				bool in = cell->input(conn.first);
				bool out = cell->output(conn.first);
				if (in && out) {
					drive(conn.second, id, PinRole::CellInout, conn.first);
					read(conn.second, id, PinRole::CellInout, conn.first);
				} else if (out) {
					drive(conn.second, id, PinRole::CellOutput, conn.first);
				} else if (in) {
					read(conn.second, id, PinRole::CellInput, conn.first);
				} else {
					// No direction: an instance of a module that is not in
					// the design, or a port the cell type does not declare.
					// Count it on both sides so it can neither hide a real
					// finding behind a guess nor raise a false one.
					drive(conn.second, id, PinRole::CellUnknown, conn.first);
					read(conn.second, id, PinRole::CellUnknown, conn.first);
					g.unknown_direction_pins_ += conn.second.size();
				}
			}
		}
	}

	void add_connects()
	{
		auto &conns = g.module_->connections();
		for (size_t i = 0; i < conns.size(); i++) {
			Node node{NodeKind::Connect, {}};
			node.connect_index = int(i);
			NodeId id = add_node(node);
			const RTLIL::SigSpec &lhs = conns[i].first, &rhs = conns[i].second;
			int width = std::min(lhs.size(), rhs.size());
			for (int k = 0; k < width; k++) {
				RTLIL::SigBit l = lhs[k], r = rhs[k];
				if (l.wire == nullptr)
					continue;
				BitId lbit = g.wire_base_.at(l.wire) + l.offset;
				if (r.wire == nullptr) {
					drivers.push_back({lbit, Pin{id, PinRole::ConnectConst, RTLIL::IdString(), k}});
					continue;
				}
				BitId rbit = g.wire_base_.at(r.wire) + r.offset;
				if (lbit == rbit)
					continue;
				aliases.push_back({lbit, AliasEdge{rbit, true}});
				aliases.push_back({rbit, AliasEdge{lbit, false}});
			}
		}
	}

	// A process assignment `lhs <= rhs`: lhs is driven, rhs is read, and each
	// lhs bit that receives a wire bit unchanged is a copy of it.
	void assign(const RTLIL::SigSig &action, NodeId id, bool is_init)
	{
		if (is_init)
			mark_init(action.first);
		else
			drive(action.first, id, PinRole::ProcAssignLhs);
		read(action.second, id, PinRole::ProcAssignRhs);
		if (is_init)
			return;
		int width = std::min(action.first.size(), action.second.size());
		for (int k = 0; k < width; k++) {
			RTLIL::SigBit l = action.first[k], r = action.second[k];
			if (l.wire != nullptr && r.wire != nullptr)
				copies.push_back({g.wire_base_.at(l.wire) + l.offset, g.wire_base_.at(r.wire) + r.offset});
		}
	}

	void add_case(const RTLIL::CaseRule &rule, NodeId id, bool is_init)
	{
		for (auto &compare : rule.compare)
			read(compare, id, PinRole::ProcCompare);
		for (auto &action : rule.actions)
			assign(action, id, is_init);
		for (auto sw : rule.switches) {
			read(sw->signal, id, PinRole::ProcSwitch);
			for (auto sub : sw->cases)
				add_case(*sub, id, is_init);
		}
	}

	static void collect_holds(const RTLIL::CaseRule &rule, dict<RTLIL::SigBit, RTLIL::SigBit> &holds)
	{
		for (auto &action : rule.actions) {
			int width = std::min(action.first.size(), action.second.size());
			for (int k = 0; k < width; k++) {
				auto found = holds.find(action.first[k]);
				if (found == holds.end())
					holds[action.first[k]] = action.second[k];
				else if (found->second != action.second[k])
					found->second = RTLIL::SigBit(RTLIL::State::Sm);
			}
		}
		for (auto sw : rule.switches)
			for (auto sub : sw->cases)
				collect_holds(*sub, holds);
	}

	void add_processes()
	{
		// Sort by name: module->processes is a dict, whose order is not stable.
		std::vector<RTLIL::Process *> procs;
		for (auto &it : g.module_->processes)
			procs.push_back(it.second);
		std::sort(procs.begin(), procs.end(),
			  [](const RTLIL::Process *a, const RTLIL::Process *b) { return a->name.str() < b->name.str(); });

		for (auto proc : procs) {
			Node node{NodeKind::Process, {}};
			node.process = proc;
			NodeId id = add_node(node);
			// A process with an `init` rule is an `initial` block.  What it
			// assigns is a power-up value: nothing drives the wire after
			// that, so it is recorded as has_init(), not as a driver.
			bool is_init = false;
			for (auto sync : proc->syncs)
				is_init = is_init || sync->type == RTLIL::SyncType::STi;
			add_case(proc->root_case, id, is_init);
			// temporary bit -> the one bit it is ever assigned (a wire
			// bit with no wire when it is assigned anything else)
			dict<RTLIL::SigBit, RTLIL::SigBit> holds;
			collect_holds(proc->root_case, holds);
			for (auto sync : proc->syncs) {
				read(sync->signal, id, PinRole::ProcSync);
				for (auto &action : sync->actions) {
					// A combinational block that assigns part of a
					// signal is given a copy of the whole of it: the
					// bits it never assigns come in as themselves
					// (`$1\x = \x`) and go out unchanged (`update \x
					// $1\x`).  That is no driver of those bits: another
					// block drives them.
					RTLIL::SigSig kept;
					int width = std::min(action.first.size(), action.second.size());
					if (sync->type == RTLIL::SyncType::STa && !is_init)
						for (int k = 0; k < width; k++) {
							auto held = holds.find(action.second[k]);
							if (held != holds.end() && held->second.wire != nullptr && held->second == action.first[k])
								continue;
							kept.first.append(action.first[k]);
							kept.second.append(action.second[k]);
						}
					else
						kept = action;
					if (kept.first.size() > 0)
						assign(kept, id, is_init);
				}
				for (auto &memwr : sync->mem_write_actions) {
					read(memwr.address, id, PinRole::ProcMemWrite);
					read(memwr.data, id, PinRole::ProcMemWrite);
					read(memwr.enable, id, PinRole::ProcMemWrite);
				}
			}
		}
	}

	// Counting sort of (bit, item) pairs into [start, items].  Stable, so the
	// items of one bit stay in the order the module was walked.
	template <typename T> void pack(std::vector<std::pair<BitId, T>> &side, std::vector<uint32_t> &start, std::vector<T> &items)
	{
		size_t nbits = g.bit_wire_.size();
		start.assign(nbits + 1, 0);
		for (auto &entry : side)
			start[entry.first + 1]++;
		for (size_t i = 0; i < nbits; i++)
			start[i + 1] += start[i];
		items.resize(side.size());
		std::vector<uint32_t> next(start.begin(), start.end() - 1);
		for (auto &entry : side)
			items[next[entry.first]++] = entry.second;
		side.clear();
		side.shrink_to_fit();
	}

	// Group bits joined by alias edges into nets (union-find), numbering nets
	// by their lowest bit so the numbering is stable.
	void build_nets()
	{
		size_t nbits = g.bit_wire_.size();
		std::vector<BitId> parent(nbits);
		for (size_t i = 0; i < nbits; i++)
			parent[i] = BitId(i);
		auto find = [&](BitId x) {
			while (parent[x] != x)
				x = parent[x] = parent[parent[x]];
			return x;
		};
		for (size_t bit = 0; bit < nbits; bit++)
			for (auto &edge : g.aliases(BitId(bit))) {
				BitId a = find(BitId(bit)), b = find(edge.other);
				if (a != b)
					parent[std::max(a, b)] = std::min(a, b);
			}
		const NetId none = NetId(-1);
		g.bit_net_.assign(nbits, none);
		NetId count = 0;
		for (size_t bit = 0; bit < nbits; bit++) {
			BitId root = find(BitId(bit));
			if (g.bit_net_[root] == none)
				g.bit_net_[root] = count++;
			g.bit_net_[bit] = g.bit_net_[root];
		}
		g.net_start_.assign(count + 1, 0);
		for (size_t bit = 0; bit < nbits; bit++)
			g.net_start_[g.bit_net_[bit] + 1]++;
		for (NetId n = 0; n < count; n++)
			g.net_start_[n + 1] += g.net_start_[n];
		g.net_members_.resize(nbits);
		std::vector<uint32_t> next(g.net_start_.begin(), g.net_start_.end() - 1);
		for (size_t bit = 0; bit < nbits; bit++)
			g.net_members_[next[g.bit_net_[bit]]++] = BitId(bit);
	}
};

ModuleGraph::ModuleGraph(RTLIL::Module *module) : module_(module)
{
	Builder builder(*this);
	builder.add_wires();
	builder.add_ports();
	builder.add_cells();
	builder.add_connects();
	builder.add_processes();
	builder.pack(builder.drivers, driver_start_, driver_pins_);
	builder.pack(builder.readers, reader_start_, reader_pins_);
	builder.pack(builder.aliases, alias_start_, alias_edges_);
	builder.pack(builder.copies, copy_start_, copy_srcs_);
	builder.build_nets();
}

RTLIL::SigBit ModuleGraph::sigbit(BitId id) const
{
	RTLIL::Wire *wire = wires_[bit_wire_[id]];
	return RTLIL::SigBit(wire, int(id - wire_base_.at(wire)));
}

// `name` for a 1-bit wire, `name [i]` (HDL index) otherwise.
static std::string wire_bit_str(const RTLIL::Wire *wire, int offset)
{
	std::string name = wire->name.unescape();
	if (wire->width == 1 && wire->start_offset == 0)
		return name;
	return stringf("%s [%d]", name, wire->upto ? wire->start_offset + wire->width - 1 - offset : wire->start_offset + offset);
}

std::string ModuleGraph::describe(const Pin &pin) const
{
	const Node &n = nodes_[pin.node];
	switch (n.kind) {
	case NodeKind::ModulePort:
		return stringf("%s port %s", pin.role == PinRole::PortInput ? "module input" : "module output",
			       wire_bit_str(n.port, pin.offset));
	case NodeKind::Cell:
		return stringf("port %s[%d] of cell %s (%s)", module_->twines().unescaped_str(pin.port), pin.offset,
			       n.cell->name.unescape(), readable_type_name(n.cell->type.unescape()));
	case NodeKind::Connect: {
		auto &conn = module_->connections()[n.connect_index];
		// A wide constant (a string, a table) is named by its width: nobody
		// reads 2000 digits, and a string can hold a path of this machine.
		if (conn.second.is_fully_const() && conn.second.size() > 64)
			return stringf("constant in connect %s = a %d-bit constant", sig_str(conn.first), conn.second.size());
		return stringf("constant in connect %s = %s", sig_str(conn.first), sig_str(conn.second));
	}
	case NodeKind::Process: {
		bool clocked = false;
		for (auto sync : n.process->syncs)
			clocked = clocked || sync->type == RTLIL::SyncType::STp || sync->type == RTLIL::SyncType::STn ||
				  sync->type == RTLIL::SyncType::STe;
		return stringf("%s in %s process %s", pin_role_name(pin.role), clocked ? "clocked" : "combinational",
			       n.process->name.unescape());
	}
	}
	return "?";
}

namespace {
int g_threads = 1;
std::mutex g_sig_str_mutex;
} // namespace

int thread_count() { return g_threads; }
void set_thread_count(int threads) { g_threads = std::max(1, threads); }

std::string sig_str(const RTLIL::SigSpec &sig)
{
	std::lock_guard<std::mutex> lock(g_sig_str_mutex);
	return std::string(log_signal(sig));
}

DesignGraph::DesignGraph(RTLIL::Design *design, const std::vector<RTLIL::Module *> &modules) : design_(design)
{
	// One graph per module, each built from its own module only.
	graphs_.resize(modules.size());
	parallel_for(modules.size(), [&](size_t i) { graphs_[i] = std::make_unique<ModuleGraph>(modules[i]); });
	for (size_t i = 0; i < modules.size(); i++)
		by_module_[modules[i]] = graphs_[i].get();
	for (auto module : modules)
		for (auto cell : module->cells())
			if (RTLIL::Module *child = design->module(cell->type))
				instances_[child].push_back(Instance{module, cell});
}

std::vector<const ModuleGraph *> DesignGraph::bottom_up() const
{
	// Depth-first post-order.  The instance hierarchy has no cycles after
	// `hierarchy`.
	std::vector<const ModuleGraph *> order;
	std::unordered_map<const ModuleGraph *, bool> done;
	std::vector<std::pair<const ModuleGraph *, bool>> stack;
	for (auto it = graphs_.rbegin(); it != graphs_.rend(); ++it)
		stack.push_back({it->get(), false});
	while (!stack.empty()) {
		auto [g, expanded] = stack.back();
		stack.pop_back();
		if (expanded) {
			order.push_back(g);
			continue;
		}
		if (done[g])
			continue;
		done[g] = true;
		stack.push_back({g, true});
		for (auto cell : g->module()->cells())
			if (RTLIL::Module *child = design_->module(cell->type))
				if (const ModuleGraph *child_graph = graph(child))
					if (!done[child_graph])
						stack.push_back({child_graph, false});
	}
	return order;
}

const ModuleGraph *DesignGraph::graph(const RTLIL::Module *module) const
{
	auto it = by_module_.find(module);
	return it == by_module_.end() ? nullptr : it->second;
}

const std::vector<DesignGraph::Instance> &DesignGraph::instances_of(const RTLIL::Module *module) const
{
	auto it = instances_.find(module);
	return it == instances_.end() ? no_instances_ : it->second;
}

} // namespace checkrtl
YOSYS_NAMESPACE_END
