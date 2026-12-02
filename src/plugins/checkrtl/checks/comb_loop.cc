// checkrtl rule `combloop`: combinational loops.
//
// The search follows the classic peeling argument.  Logic that is driven,
// directly or not, only from primary inputs cannot be on a loop; neither can
// logic that only drives primary outputs.  So:
//
//   1. repeatedly delete every node of the combinational graph that has no
//      incoming arc left, and every node that has no outgoing arc left;
//   2. what remains is the loops, plus any logic that sits between two loops;
//   3. the strongly connected components of the remainder are the loops.
//
// Registers are not in the graph (comb_graph.h), so a path through a flip-flop
// is cut before the peeling starts.
//
// A component whose arcs are all plain copies is RTLIL's way of writing "keep
// the old value" (`\q -> $0\q -> \q`): a latch, not a loop.  It is skipped.
//
// One loop is one finding.  A bus where every bit has its own identical loop
// (`assign a = ~b; assign b = a;` on vectors) is one finding for the bus.

#include <algorithm>
#include <map>
#include <set>

#include "../check.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

namespace {

struct LoopFinder {
	const CombGraph &cg;
	const ModuleGraph &graph;
	std::vector<bool> alive;
	// Strongly connected components of the remainder, as lists of nodes.
	std::vector<std::vector<CombNode>> components;
	size_t peeled = 0;

	explicit LoopFinder(const CombGraph &cg) : cg(cg), graph(cg.graph()), alive(cg.num_nodes(), true)
	{
		peel();
		find_components();
	}

	void peel()
	{
		size_t n = cg.num_nodes();
		std::vector<uint32_t> indeg(n, 0), outdeg(n, 0);
		// Reverse adjacency, needed to update fan-out counts.
		std::vector<uint32_t> in_start(n + 1, 0);
		for (CombNode v = 0; v < n; v++)
			for (auto &arc : cg.out(v)) {
				outdeg[v]++;
				indeg[arc.to]++;
				in_start[arc.to + 1]++;
			}
		for (size_t i = 0; i < n; i++)
			in_start[i + 1] += in_start[i];
		std::vector<CombNode> in_nodes(cg.num_arcs());
		std::vector<uint32_t> next(in_start.begin(), in_start.end() - 1);
		for (CombNode v = 0; v < n; v++)
			for (auto &arc : cg.out(v))
				in_nodes[next[arc.to]++] = v;

		std::vector<CombNode> work;
		for (CombNode v = 0; v < n; v++)
			if (indeg[v] == 0 || outdeg[v] == 0)
				work.push_back(v);
		while (!work.empty()) {
			CombNode v = work.back();
			work.pop_back();
			if (!alive[v])
				continue;
			alive[v] = false;
			peeled++;
			for (auto &arc : cg.out(v))
				if (alive[arc.to] && --indeg[arc.to] == 0)
					work.push_back(arc.to);
			for (uint32_t i = in_start[v]; i < in_start[v + 1]; i++)
				if (alive[in_nodes[i]] && --outdeg[in_nodes[i]] == 0)
					work.push_back(in_nodes[i]);
		}
	}

	// Tarjan's algorithm on the remainder, without recursion.
	void find_components()
	{
		size_t n = cg.num_nodes();
		const uint32_t unvisited = uint32_t(-1);
		std::vector<uint32_t> index(n, unvisited), low(n, 0);
		std::vector<bool> on_stack(n, false);
		std::vector<CombNode> stack;
		struct Frame {
			CombNode node;
			uint32_t arc;
		};
		std::vector<Frame> frames;
		uint32_t counter = 0;
		for (CombNode root = 0; root < n; root++) {
			if (!alive[root] || index[root] != unvisited)
				continue;
			frames.push_back({root, 0});
			index[root] = low[root] = counter++;
			stack.push_back(root);
			on_stack[root] = true;
			while (!frames.empty()) {
				CombNode v = frames.back().node;
				Range<CombGraph::Arc> arcs = cg.out(v);
				if (frames.back().arc < arcs.size()) {
					CombNode w = arcs[frames.back().arc++].to;
					if (!alive[w])
						continue;
					if (index[w] == unvisited) {
						index[w] = low[w] = counter++;
						stack.push_back(w);
						on_stack[w] = true;
						frames.push_back({w, 0});
					} else if (on_stack[w]) {
						low[v] = std::min(low[v], index[w]);
					}
					continue;
				}
				frames.pop_back();
				if (!frames.empty())
					low[frames.back().node] = std::min(low[frames.back().node], low[v]);
				if (low[v] != index[v])
					continue;
				std::vector<CombNode> component;
				CombNode w;
				do {
					w = stack.back();
					stack.pop_back();
					on_stack[w] = false;
					component.push_back(w);
				} while (w != v);
				if (is_loop(component))
					components.push_back(std::move(component));
			}
		}
	}

	// A component is a loop when it has an arc inside it that is not a plain
	// copy.  A single node needs an arc to itself.
	bool is_loop(std::vector<CombNode> &component) const
	{
		std::sort(component.begin(), component.end());
		for (CombNode v : component)
			for (auto &arc : cg.out(v))
				if (!arc.copy && std::binary_search(component.begin(), component.end(), arc.to))
					return true;
		return false;
	}

	// The name to show for a net: a name the designer wrote if it has one.
	RTLIL::SigBit best_name(CombNode net) const
	{
		RTLIL::SigBit best;
		int best_score = INT_MAX;
		for (BitId bit : graph.net_bits(NetId(net))) {
			RTLIL::SigBit sig = graph.sigbit(bit);
			std::string name = sig.wire->name.unescape();
			int score = (sig.wire->name.isPublic() ? 0 : 2) + (name.find("$func$") != std::string::npos ? 1 : 0);
			if (score < best_score)
				best = sig, best_score = score;
		}
		return best;
	}

	// One shortest cycle through `start`, staying inside `component`.
	std::vector<CombNode> cycle_through(CombNode start, const std::vector<CombNode> &component) const
	{
		std::map<CombNode, CombNode> parent;
		std::vector<CombNode> queue = {start};
		for (size_t head = 0; head < queue.size(); head++) {
			CombNode v = queue[head];
			for (auto &arc : cg.out(v)) {
				if (arc.to == start) {
					std::vector<CombNode> path = {v};
					while (path.back() != start)
						path.push_back(parent.at(path.back()));
					std::reverse(path.begin(), path.end());
					return path;
				}
				if (!std::binary_search(component.begin(), component.end(), arc.to) || parent.count(arc.to))
					continue;
				parent[arc.to] = v;
				queue.push_back(arc.to);
			}
		}
		return {start};
	}
};

struct CombLoopCheck : Check {
	std::vector<Rule> rules() const override { return {{"combloop", "a combinational loop: a signal that depends on itself with no register in between"}}; }

	void run(const CheckContext &context, const ModuleGraph &graph, Reporter &reporter) const override
	{
		if (!context.enabled.count("combloop") || context.comb == nullptr)
			return;
		const CombGraph *cg = context.comb->of(&graph);
		if (cg == nullptr)
			return;
		LoopFinder finder(*cg);

		// Loops that go through the same wires, one per bit, are one finding.
		struct Group {
			RTLIL::Wire *wire = nullptr;
			int lo = INT_MAX, hi = INT_MIN, loops = 0;
			size_t signals = 0;
			std::vector<std::string> path;
		};
		std::map<std::string, Group> groups;
		for (auto &component : finder.components) {
			// Start from a name the designer wrote, if the loop has one.
			RTLIL::SigBit start_sig;
			CombNode start = component[0];
			std::set<std::string> wires;
			size_t signals = 0;
			for (CombNode v : component) {
				if (!cg->is_net(v))
					continue;
				signals++;
				RTLIL::SigBit sig = finder.best_name(v);
				wires.insert(sig.wire->name.unescape());
				bool better = start_sig.wire == nullptr || (sig.wire->name.isPublic() && !start_sig.wire->name.isPublic());
				if (better)
					start_sig = sig, start = v;
			}
			if (start_sig.wire == nullptr)
				continue;
			std::string key;
			for (auto &name : wires)
				key += name + "\n";
			Group &group = groups[key];
			group.loops++;
			if (group.wire == nullptr || group.wire == start_sig.wire) {
				if (group.wire == nullptr) {
					group.wire = start_sig.wire;
					group.signals = signals;
					for (CombNode v : finder.cycle_through(start, component))
						group.path.push_back(cg->is_net(v) ? std::string(log_signal(finder.best_name(v))) : cg->describe_helper(v));
				}
				group.lo = std::min(group.lo, start_sig.offset);
				group.hi = std::max(group.hi, start_sig.offset);
			}
		}

		for (auto &it : groups) {
			Group &group = it.second;
			std::string path;
			size_t shown = 0;
			for (auto &name : group.path) {
				if (++shown > size_t(std::max(2, context.options.max_pins * 3))) {
					path += " -> ...";
					break;
				}
				path += (path.empty() ? "" : " -> ") + name;
			}
			path += " -> " + group.path.front();
			Finding f{"combloop", "combloop", graph.module(), group.wire, group.lo, group.hi, "", group.path, "", 1, group.hi - group.lo + 1};
			if (group.loops > 1)
				f.text = stringf("%d combinational loops, one per bit, each through %d signal bit%s: %s", group.loops,
						 int(group.signals), group.signals == 1 ? "" : "s", path);
			else
				f.text = stringf("combinational loop through %d signal bit%s: %s", int(group.signals),
						 group.signals == 1 ? "" : "s", path);
			reporter.report(std::move(f));
		}
	}
};

} // namespace

std::unique_ptr<Check> make_comb_loop_check() { return std::make_unique<CombLoopCheck>(); }

} // namespace checkrtl
YOSYS_NAMESPACE_END
