// checkrtl rule `depth`: long combinational paths.
//
// The number of logic levels between two registers decides how fast the
// design can be clocked.  Before synthesis there are no gates to count, but
// the RTL operators are there, and a path that goes through sixty of them
// will not become a short one.  The rule measures, for every register and
// every output of a top module, the longest path that ends there, in LEVELS:
//
//   * one level per operator cell (`$add`, `$mux`, `$eq` ...), whatever its
//     width: a 64-bit adder counts like a 2-bit one;
//   * a chain of the same associative operator (`a | b | c | d ...`, what a
//     `case` item with many labels becomes) counts as the balanced tree any
//     synthesis tool makes of it: log2 of its number of operands;
//   * one level per assignment under a condition in an always block, and one
//     more for every level of nesting of that condition;
//   * nothing for a plain copy, and nothing for a module port.
//
// A path does not stop at a module boundary, so the measure is taken on the
// DESIGN graph, not module by module: one node per net of every instance
// (and per helper node of its processes), the combinational arcs of each
// instance, and an arc of no weight across every port connection, both
// ways (parent net -> child input, child output -> parent net).  A module
// instantiated ten times is ten sets of nodes: the same register is at the
// end of a different path in each.  The longest path to every node is one
// depth-first pass over that graph.
//
// A path starts at a register or latch output, at an input of a top module,
// or at a net nothing drives.  A path through a combinational loop has no
// length: the loop is cut (`combloop` reports it).
//
// Reported: the paths longer than `-max-depth <n>` levels (default 40), with
// where the path starts in the design.  The registers of one instance that
// capture paths from the same start are one finding, on the deepest of them.

#include "../clock_elab.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

namespace {

using Elab = DesignCdc::Elab;
const int kNone = -1000000000;
const uint32_t kNoNode = uint32_t(-1);

// What does not change from one instance of a module to the next.
struct ModuleInfo {
	std::vector<int> input_bit;                                                     // net -> an input port bit on it, or -1
	std::unordered_map<CombNode, std::vector<std::pair<uint32_t, BitId>>> child_out; // net -> (instance, child output bit)
	// The output nets of a tree of one associative operator: the operands
	// of the whole tree, and the depth of the balanced tree.
	struct Tree {
		std::vector<CombNode> leaves;
		int weight = 1;
	};
	std::unordered_map<CombNode, Tree> trees;
	// Per node, what the maps above and the registers say about it: most
	// nodes are none of these, and the pass asks for every node.
	enum : uint8_t { kStart = 1, kTree = 2, kChildOut = 4, kLoop = 8 };
	std::vector<uint8_t> flags;
};


// The design graph: node `base[ci] + n` is node `n` of the combinational
// graph of instance `ci`.
struct DesignDepth {
	Elab &e;
	std::unordered_map<const ModuleSeq *, std::unique_ptr<ModuleInfo>> modules;
	std::vector<const ModuleInfo *> info; // per instance
	std::vector<uint32_t> base;           // per instance, and one past the last
	// Per instance: the net of the instance above connected to each net
	// that carries an input port.
	std::vector<std::unordered_map<CombNode, CombNode>> up;
	std::vector<int> depth;
	std::vector<uint32_t> pred; // where the longest path comes from; kNoNode at its start

	explicit DesignDepth(Elab &e) : e(e) {}

	const ModuleInfo *module_info(const ModuleSeq *seq)
	{
		auto it = modules.find(seq);
		if (it != modules.end())
			return it->second.get();
		auto owned = std::make_unique<ModuleInfo>();
		ModuleInfo &m = *owned;
		const ModuleGraph &g = seq->graph();
		m.input_bit.assign(g.num_nets(), -1);
		for (auto wire : g.wires())
			if (wire->port_input)
				for (int k = 0; k < wire->width; k++)
					m.input_bit[g.net(g.wire_base(wire) + k)] = int(g.wire_base(wire) + k);
		for (uint32_t i = 0; i < seq->insts().size(); i++) {
			const ModuleSeq::Inst &inst = seq->insts()[i];
			if (inst.child == nullptr)
				continue;
			const ModuleGraph &cgraph = inst.child->graph();
			for (auto &conn : inst.cell->connections()) {
				RTLIL::Wire *port = cgraph.module()->wire(conn.first);
				if (port == nullptr || !port->port_output)
					continue;
				for (int k = 0; k < conn.second.size() && k < port->width; k++)
					if (seq->net_of(conn.second[k]) != Elab::none)
						m.child_out[seq->net_of(conn.second[k])].push_back({i, cgraph.wire_base(port) + k});
			}
		}
		find_trees(seq, m);
		const CombGraph &cg = seq->comb();
		m.flags.assign(cg.num_nodes(), 0);
		for (CombNode n = 0; n < cg.num_nodes(); n++) {
			if (cg.is_net(n) && (seq->regs_driving(n) != nullptr || cg.is_latch(n)))
				m.flags[n] |= ModuleInfo::kStart;
			if (cg.loop_of(n) != 0)
				m.flags[n] |= ModuleInfo::kLoop;
		}
		for (auto &it : m.trees)
			m.flags[it.first] |= ModuleInfo::kTree;
		for (auto &it : m.child_out)
			m.flags[it.first] |= ModuleInfo::kChildOut;
		return (modules[seq] = std::move(owned)).get();
	}

	void find_trees(const ModuleSeq *seq, ModuleInfo &m)
	{
		const ModuleGraph &g = seq->graph();
		auto associative = [](RTLIL::Cell *cell) {
			return cell->type.in(ID($or), ID($and), ID($xor), ID($logic_or), ID($logic_and));
		};
		// A cell whose output only feeds one other cell of its type is
		// inside a tree; `inner` maps its output nets to (cell, bit).
		std::unordered_map<RTLIL::Cell *, RTLIL::Cell *> parent;
		std::unordered_map<NetId, std::pair<RTLIL::Cell *, int>> inner;
		for (auto cell : g.module()->cells()) {
			if (!associative(cell))
				continue;
			RTLIL::Cell *reader = nullptr;
			bool ok = true;
			const RTLIL::SigSpec &y = cell->getPort(ID::Y);
			for (auto &bit : y) {
				if (bit.wire == nullptr) {
					ok = false;
					break;
				}
				for (BitId name : g.net_bits(g.net(g.bit_id(bit))))
					for (auto &pin : g.readers(name)) {
						const Node &node = g.node(pin.node);
						if (node.kind != NodeKind::Cell || pin.role != PinRole::CellInput || node.cell->type != cell->type ||
						    (reader != nullptr && reader != node.cell))
							ok = false;
						else
							reader = node.cell;
					}
			}
			if (!ok || reader == nullptr || reader == cell)
				continue;
			parent[cell] = reader;
			for (int k = 0; k < y.size(); k++)
				inner[g.net(g.bit_id(y[k]))] = {cell, k};
		}
		if (parent.empty())
			return;
		for (auto root : g.module()->cells()) {
			if (!associative(root) || parent.count(root))
				continue;
			bool bitwise = root->type.in(ID($or), ID($and), ID($xor));
			const RTLIL::SigSpec &y = root->getPort(ID::Y);
			for (int k = 0; k < y.size(); k++) {
				if (y[k].wire == nullptr)
					continue;
				ModuleInfo::Tree tree;
				int cells = 0;
				std::vector<std::pair<RTLIL::Cell *, int>> todo = {{root, k}};
				while (!todo.empty()) {
					auto [cell, offset] = todo.back();
					todo.pop_back();
					cells++;
					for (auto port : {ID::A, ID::B}) {
						const RTLIL::SigSpec &sig = cell->getPort(port);
						for (int b = 0; b < sig.size(); b++) {
							if ((bitwise && b != offset) || sig[b].wire == nullptr)
								continue;
							NetId net = g.net(g.bit_id(sig[b]));
							auto in = inner.find(net);
							if (in != inner.end() && parent[in->second.first] == cell)
								todo.push_back(in->second);
							else
								tree.leaves.push_back(CombNode(net));
						}
					}
				}
				if (cells < 3)
					continue; // two cells are two levels either way
				while ((1 << tree.weight) < cells + 1)
					tree.weight++;
				m.trees[CombNode(g.net(g.bit_id(y[k])))] = std::move(tree);
			}
		}
	}

	// Consecutive questions are mostly about the same instance.
	mutable uint32_t last_instance = 0;
	uint32_t instance_of(uint32_t node) const
	{
		if (node < base[last_instance] || node >= base[last_instance + 1])
			last_instance = uint32_t(std::upper_bound(base.begin(), base.end(), node) - base.begin()) - 1;
		return last_instance;
	}

	void build()
	{
		size_t n_inst = e.ctx.size();
		info.resize(n_inst);
		base.resize(n_inst + 1);
		up.resize(n_inst);
		uint64_t total = 0;
		for (uint32_t ci = 0; ci < n_inst; ci++) {
			const ModuleSeq *seq = e.dc.instances_[ci].seq;
			info[ci] = module_info(seq);
			base[ci] = uint32_t(total);
			total += seq->comb().num_nodes();
			if (total >= kNoNode)
				log_error("checkrtl depth: the elaborated design has more than 4 billion nodes.\n");
		}
		base[n_inst] = uint32_t(total);
		for (uint32_t ci = 0; ci < n_inst; ci++) {
			const ModuleSeq *seq = e.dc.instances_[ci].seq;
			for (uint32_t i = 0; i < seq->insts().size(); i++) {
				int child = e.ctx[ci].children[i];
				const ModuleSeq::Inst &inst = seq->insts()[i];
				if (child < 0 || inst.child == nullptr)
					continue;
				const ModuleGraph &cgraph = inst.child->graph();
				for (auto &conn : inst.cell->connections()) {
					RTLIL::Wire *port = cgraph.module()->wire(conn.first);
					if (port == nullptr || !port->port_input)
						continue;
					for (int k = 0; k < conn.second.size() && k < port->width; k++) {
						CombNode net = seq->net_of(conn.second[k]);
						if (net != Elab::none)
							up[child][CombNode(cgraph.net(cgraph.wire_base(port) + k))] = net;
					}
				}
			}
		}
	}

	struct In {
		uint32_t from;
		int weight;
	};

	// The arcs into a node of the design graph.  Returns false for a node
	// where a path starts (a register or latch output).
	bool collect(uint32_t node, std::vector<In> &ins) const
	{
		ins.clear();
		uint32_t ci = instance_of(node);
		CombNode n = node - base[ci];
		const ModuleSeq *seq = e.dc.instances_[ci].seq;
		const CombGraph &cg = seq->comb();
		const ModuleInfo &m = *info[ci];
		bool net = cg.is_net(n);
		uint8_t flags = m.flags[n];
		if (flags & ModuleInfo::kStart)
			return false;
		if (flags & ModuleInfo::kLoop)
			return true; // a loop has no length: cut
		if (flags & ModuleInfo::kTree) {
			const ModuleInfo::Tree &tree = m.trees.find(n)->second;
			for (CombNode leaf : tree.leaves)
				ins.push_back({base[ci] + leaf, tree.weight});
			return true;
		}
		// Out of an instance below: the path goes on inside it.  The arcs
		// this module's own graph has into such a net stand for the
		// instance (its outputs as a function of its inputs, the reset of
		// a register output included): they are the same paths, summarised,
		// and must not be followed a second time.
		bool from_instance = false;
		if (flags & ModuleInfo::kChildOut)
			for (auto &out : m.child_out.find(n)->second) {
				int child = e.ctx[ci].children[out.first];
				if (child >= 0) {
					ins.push_back({base[child] + CombNode(e.dc.instances_[child].seq->graph().net(out.second)), 0});
					from_instance = true;
				}
			}
		if (!from_instance)
			for (auto &arc : cg.in(n)) {
				if (arc.latched)
					continue;
				int weight = arc.copy ? 0 : net ? 1 : cg.is_net(arc.to) ? 0 : 1;
				ins.push_back({base[ci] + arc.to, weight});
			}
		if (!net)
			return true;
		// In from the instance above.
		int parent = e.dc.instances_[ci].parent;
		if (parent >= 0 && m.input_bit[n] >= 0) {
			auto above = up[ci].find(n);
			if (above != up[ci].end())
				ins.push_back({base[parent] + above->second, 0});
		}
		return true;
	}

	// The longest path to every node: a depth-first pass, each node
	// settled once every node it depends on is.
	void compute()
	{
		size_t n_nodes = base.back();
		depth.assign(n_nodes, kNone);
		pred.assign(n_nodes, kNoNode);
		std::vector<uint8_t> state(n_nodes, 0); // 0 new, 1 open, 2 done
		std::vector<In> ins;
		std::vector<uint32_t> stack;
		for (uint32_t root = 0; root < n_nodes; root++) {
			if (state[root] != 0)
				continue;
			stack.push_back(root);
			while (!stack.empty()) {
				uint32_t n = stack.back();
				if (state[n] == 2) {
					stack.pop_back();
					continue;
				}
				if (!collect(n, ins)) {
					depth[n] = 0;
					state[n] = 2;
					stack.pop_back();
					continue;
				}
				if (state[n] == 0) {
					state[n] = 1;
					bool pushed = false;
					for (auto &in : ins)
						if (state[in.from] == 0) {
							stack.push_back(in.from);
							pushed = true;
						}
					if (pushed)
						continue;
				}
				// Every source is known (an open one is a cycle: cut).
				int best = kNone;
				uint32_t from = kNoNode;
				for (auto &in : ins)
					if (state[in.from] == 2 && depth[in.from] > kNone / 2 && depth[in.from] + in.weight > best) {
						best = depth[in.from] + in.weight;
						from = in.from;
					}
				// A net nothing drives (an input of a top module, a
				// constant on a port): a path can start here.
				if (ins.empty() && best < 0) {
					uint32_t ci = instance_of(n);
					if (e.dc.instances_[ci].seq->comb().is_net(n - base[ci]) && !(info[ci]->flags[n - base[ci]] & ModuleInfo::kLoop))
						best = 0;
				}
				depth[n] = best;
				pred[n] = from;
				state[n] = 2;
				stack.pop_back();
			}
		}
	}
};

std::string name_of(const ModuleGraph &g, CombNode n)
{
	RTLIL::SigBit best;
	for (BitId bit : g.net_bits(NetId(n))) {
		RTLIL::SigBit sig = g.sigbit(bit);
		if (best.wire == nullptr || (sig.wire->name.isPublic() && !best.wire->name.isPublic()))
			best = sig;
	}
	return Elab::bit_name(best);
}


} // namespace

void depth_run(Elab &e, int max_depth)
{
	DesignDepth d(e);
	d.build();
	d.compute();

	// Where the longest path to a node starts.
	std::vector<uint32_t> start_memo(d.base.back(), kNoNode);
	std::vector<uint32_t> walked;
	auto start_of = [&](uint32_t n) {
		walked.clear();
		uint32_t s = n;
		while (start_memo[s] == kNoNode && d.pred[s] != kNoNode) {
			walked.push_back(s);
			s = d.pred[s];
		}
		if (start_memo[s] != kNoNode)
			s = start_memo[s];
		for (uint32_t w : walked)
			start_memo[w] = s;
		return s;
	};
	auto origin_of = [&](uint32_t start) -> std::string {
		uint32_t ci = d.instance_of(start);
		const ModuleSeq *seq = e.dc.instances_[ci].seq;
		if (!seq->comb().is_net(start - d.base[ci]))
			return "a constant";
		return e.qualified(ci, name_of(seq->graph(), start - d.base[ci]));
	};

	for (uint32_t ci = 0; ci < e.ctx.size(); ci++) {
		const ModuleSeq *seq = e.dc.instances_[ci].seq;
		const ModuleGraph &g = seq->graph();
		const CombGraph &cg = seq->comb();
		uint32_t base = d.base[ci], end_of_instance = d.base[ci + 1];

		// The endpoints: what registers capture, and the outputs of a top
		// module.  Per wire, its worst bit.
		struct Worst {
			int depth = kNone;
			BitId bit = 0;
			uint32_t end = kNoNode;
		};
		std::map<RTLIL::Wire *, Worst> worst;
		auto endpoint = [&](BitId bit, CombNode local) {
			if (local == Elab::none || d.depth[base + local] <= max_depth)
				return;
			Worst &w = worst[g.sigbit(bit).wire];
			if (d.depth[base + local] > w.depth)
				w = Worst{d.depth[base + local], bit, base + local};
		};
		for (auto &reg : seq->regs()) {
			endpoint(reg.q, reg.d);
			for (CombNode control : reg.controls)
				endpoint(reg.q, control);
		}
		if (e.dc.instances_[ci].parent < 0)
			for (auto wire : g.wires())
				if (wire->port_output)
					for (int k = 0; k < wire->width; k++)
						endpoint(g.wire_base(wire) + k, CombNode(g.net(g.wire_base(wire) + k)));

		// One finding per start of path: the endpoints that share it are
		// the same logic cone, seen from each of its registers.
		struct Group {
			Worst worst;
			std::vector<std::pair<int, std::string>> others; // (depth, name)
		};
		std::map<std::pair<bool, std::string>, Group> groups; // (is a register, origin)
		for (auto &it : worst) {
			bool is_reg = !it.first->port_output || seq->regs_driving(CombNode(g.net(it.second.bit))) != nullptr;
			Group &group = groups[{is_reg, origin_of(start_of(it.second.end))}];
			// (a tie goes to the first name: the order of `worst` is not one)
			if (it.second.depth > group.worst.depth ||
			    (it.second.depth == group.worst.depth && group.worst.end != kNoNode &&
			     it.first->name.unescape() < g.sigbit(group.worst.bit).wire->name.unescape())) {
				if (group.worst.end != kNoNode)
					group.others.push_back({group.worst.depth, g.sigbit(group.worst.bit).wire->name.unescape()});
				group.worst = it.second;
			} else {
				group.others.push_back({it.second.depth, it.first->name.unescape()});
			}
		}
		for (auto &it : groups) {
			const Worst &w = it.second.worst;
			bool is_reg = it.first.first;
			// Back along the path: the named nets of this instance it goes
			// through (it can dip into the instances below on the way),
			// and the port it came in on from the instance above.
			std::string via, entry;
			int named = 0, entry_depth = 0;
			auto inside = [&](uint32_t n) { return n >= base && n < end_of_instance; };
			for (uint32_t n = w.end; d.pred[n] != kNoNode;) {
				uint32_t from = d.pred[n];
				if (inside(n) && !inside(from) && cg.is_net(n - base) && d.info[ci]->input_bit[n - base] >= 0) {
					entry = name_of(g, n - base);
					entry_depth = d.depth[n];
					break;
				}
				n = from;
				if (inside(n) && cg.is_net(n - base) && named < 3 && d.pred[n] != kNoNode && d.info[ci]->input_bit[n - base] < 0) {
					std::string name = name_of(g, n - base);
					if (name.find('$') == std::string::npos && via.find(name) == std::string::npos) {
						via = name + (via.empty() ? "" : ", ") + via;
						named++;
					}
				}
			}
			std::string text = stringf("the longest combinational path %s is %d level%s deep (limit %d); it starts at %s",
						   is_reg ? "into this register" : "to this output", w.depth, w.depth == 1 ? "" : "s", max_depth,
						   it.first.second);
			if (!entry.empty() && entry_depth > 0)
				text += stringf(", enters this instance on %s after %d level%s", entry, entry_depth, entry_depth == 1 ? "" : "s");
			if (!via.empty())
				text += " and goes through " + via;
			if (!it.second.others.empty()) {
				auto &others = it.second.others;
				std::sort(others.begin(), others.end(), [](auto &a, auto &b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
				text += stringf("; %d more %s of this instance end%s a path from the same start: ", int(others.size()),
						is_reg ? (others.size() == 1 ? "register" : "registers") : (others.size() == 1 ? "output" : "outputs"),
						others.size() == 1 ? "s" : "");
				for (size_t k = 0; k < others.size() && k < 4; k++)
					text += stringf("%s%s (%d)", k ? ", " : "", others[k].second, others[k].first);
				if (others.size() > 4)
					text += stringf(", +%d more", int(others.size()) - 4);
			}
			e.add_finding("depth", "path", ci, w.bit, text, {"from " + it.first.second});
		}
	}
}

} // namespace checkrtl
YOSYS_NAMESPACE_END
