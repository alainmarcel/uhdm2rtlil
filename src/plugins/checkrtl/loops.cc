// checkrtl: combinational loop search.  See loops.h.

#include "loops.h"

#include <algorithm>
#include <map>

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

ModuleLoops::ModuleLoops(CombGraph &cg) : cg_(cg), graph_(cg.graph()), alive_(cg.num_nodes(), true)
{
	peel();
	find_components();
	// Loops in a stable order: by their lowest node.
	std::sort(loops_.begin(), loops_.end());
	for (size_t i = 0; i < loops_.size(); i++)
		for (CombNode node : loops_[i])
			cg.set_loop(node, uint32_t(i + 1));
}

void ModuleLoops::peel()
{
	size_t n = cg_.num_nodes();
	std::vector<uint32_t> indeg(n, 0), outdeg(n, 0);
	// Reverse adjacency, needed to update fan-out counts.
	std::vector<uint32_t> in_start(n + 1, 0);
	for (CombNode v = 0; v < n; v++)
		for (auto &arc : cg_.out(v)) {
			outdeg[v]++;
			indeg[arc.to]++;
			in_start[arc.to + 1]++;
		}
	for (size_t i = 0; i < n; i++)
		in_start[i + 1] += in_start[i];
	std::vector<CombNode> in_nodes(cg_.num_arcs());
	std::vector<uint32_t> next(in_start.begin(), in_start.end() - 1);
	for (CombNode v = 0; v < n; v++)
		for (auto &arc : cg_.out(v))
			in_nodes[next[arc.to]++] = v;

	std::vector<CombNode> work;
	for (CombNode v = 0; v < n; v++)
		if (indeg[v] == 0 || outdeg[v] == 0)
			work.push_back(v);
	while (!work.empty()) {
		CombNode v = work.back();
		work.pop_back();
		if (!alive_[v])
			continue;
		alive_[v] = false;
		peeled_++;
		for (auto &arc : cg_.out(v))
			if (alive_[arc.to] && --indeg[arc.to] == 0)
				work.push_back(arc.to);
		for (uint32_t i = in_start[v]; i < in_start[v + 1]; i++)
			if (alive_[in_nodes[i]] && --outdeg[in_nodes[i]] == 0)
				work.push_back(in_nodes[i]);
	}
}

// Tarjan's algorithm on the remainder, without recursion.
void ModuleLoops::find_components()
{
	size_t n = cg_.num_nodes();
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
		if (!alive_[root] || index[root] != unvisited)
			continue;
		frames.push_back({root, 0});
		index[root] = low[root] = counter++;
		stack.push_back(root);
		on_stack[root] = true;
		while (!frames.empty()) {
			CombNode v = frames.back().node;
			Range<CombGraph::Arc> arcs = cg_.out(v);
			if (frames.back().arc < arcs.size()) {
				CombNode w = arcs[frames.back().arc++].to;
				if (!alive_[w])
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
				loops_.push_back(std::move(component));
		}
	}
}

// A component is a loop when it has an arc inside it that is not a plain
// copy.  A single node needs an arc to itself.
bool ModuleLoops::is_loop(std::vector<CombNode> &component) const
{
	std::sort(component.begin(), component.end());
	for (CombNode v : component)
		for (auto &arc : cg_.out(v))
			if (!arc.copy && std::binary_search(component.begin(), component.end(), arc.to))
				return true;
	return false;
}

RTLIL::SigBit ModuleLoops::best_name(CombNode net) const
{
	RTLIL::SigBit best;
	int best_score = INT_MAX;
	for (BitId bit : graph_.net_bits(NetId(net))) {
		RTLIL::SigBit sig = graph_.sigbit(bit);
		std::string name = sig.wire->name.unescape();
		int score = (sig.wire->name.isPublic() ? 0 : 2) + (name.find("$func$") != std::string::npos ? 1 : 0);
		if (score < best_score)
			best = sig, best_score = score;
	}
	return best;
}

std::vector<CombNode> ModuleLoops::cycle_through(CombNode start, const std::vector<CombNode> &component) const
{
	std::map<CombNode, CombNode> parent;
	std::vector<CombNode> queue = {start};
	for (size_t head = 0; head < queue.size(); head++) {
		CombNode v = queue[head];
		for (auto &arc : cg_.out(v)) {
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

DesignLoops::DesignLoops(const DesignGraph &design, DesignCombGraph &comb)
{
	// The loops of a module are found in its own graph, and marked on it.
	std::vector<std::pair<CombGraph *, std::unique_ptr<ModuleLoops> *>> work;
	for (auto &graph : design.modules())
		if (CombGraph *cg = comb.mutable_of(graph.get()))
			work.push_back({cg, &loops_[graph.get()]});
	parallel_for(work.size(), [&](size_t i) { *work[i].second = std::make_unique<ModuleLoops>(*work[i].first); });
	for (auto &it : work) {
		size_t n = (*it.second)->loops().size();
		num_loops_ += n;
		modules_with_loops_ += n > 0;
	}
}

const ModuleLoops *DesignLoops::of(const ModuleGraph *graph) const
{
	auto it = loops_.find(graph);
	return it == loops_.end() ? nullptr : it->second.get();
}

} // namespace checkrtl
YOSYS_NAMESPACE_END
