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
//   * one level per assignment under a condition in an always block, and one
//     more for every level of nesting of that condition;
//   * nothing for a plain copy.
//
// It is a design-level measure: a path is followed through module ports, up
// and down the hierarchy, from the register (or top-level input) that
// launches it to the register (or top-level output) that captures it.  Each
// module is first summarised (the longest path from inside it to each
// output, and from its inputs to each output); the instances are then walked
// from the top, each receiving the levels already accumulated on its inputs.
//
// A latch output starts a path, like a register.  A path through a
// combinational loop has no length: the loop is cut (`combloop` reports it).
//
// Reported: the paths longer than `-max-depth <n>` levels (default 40), one
// finding per captured signal, with the worst bit and where its path starts.

#include "../clock_elab.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

namespace {

using Elab = DesignCdc::Elab;
const int kNone = -1000000000;

// What does not change from one instance of a module to the next.
struct ModuleDepth {
	std::vector<int> input_bit;                                               // net -> an input port bit on it, or -1
	std::unordered_map<CombNode, std::vector<std::pair<uint32_t, BitId>>> child_out; // net -> (instance, child output bit)
	// Per output port bit: the longest path that starts inside the module,
	// and the longest one that starts on an input port.
	std::unordered_map<BitId, int> internal, through;
};

struct DepthAnalysis {
	Elab &e;
	std::unordered_map<const ModuleSeq *, std::unique_ptr<ModuleDepth>> modules;

	explicit DepthAnalysis(Elab &e) : e(e) {}

	enum Mode {
		Internal, // paths that start inside the module
		Through,  // paths that start on an input port
		Instance, // both, with what arrives on the input ports
	};

	struct Result {
		std::vector<int> depth;
		std::vector<CombNode> pred; // where the longest path comes from; none at its start
	};

	const ModuleDepth &module_depth(const ModuleSeq *seq)
	{
		auto it = modules.find(seq);
		if (it != modules.end())
			return *it->second;
		auto owned = std::make_unique<ModuleDepth>();
		ModuleDepth &m = *owned;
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
			module_depth(inst.child); // children first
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
		modules[seq] = std::move(owned);
		std::unordered_map<BitId, int> no_arrival;
		for (int mode : {Internal, Through}) {
			Result r = compute(seq, Mode(mode), no_arrival);
			for (auto wire : g.wires())
				if (wire->port_output)
					for (int k = 0; k < wire->width; k++) {
						BitId bit = g.wire_base(wire) + k;
						int depth = r.depth[g.net(bit)];
						if (depth > kNone / 2)
							(mode == Internal ? m.internal : m.through)[bit] = depth;
					}
		}
		return m;
	}

	// The longest path to every node of one module.
	Result compute(const ModuleSeq *seq, Mode mode, const std::unordered_map<BitId, int> &arrival)
	{
		const ModuleDepth &m = *modules.at(seq);
		const CombGraph &cg = seq->comb();
		size_t n_nodes = cg.num_nodes();
		Result r;
		r.depth.assign(n_nodes, kNone);
		r.pred.assign(n_nodes, Elab::none);
		std::vector<uint8_t> state(n_nodes, 0); // 0 new, 1 open, 2 done
		// The arcs into a node from child instances, with their weight.
		struct In {
			CombNode from;
			int weight;
		};
		std::vector<In> ins;
		auto start_value = [&](CombNode n, bool &is_start) {
			is_start = true;
			if (!cg.is_net(n)) {
				is_start = false;
				return kNone;
			}
			if (seq->regs_driving(n) != nullptr || cg.is_latch(n))
				return mode == Through ? kNone : 0;
			if (m.input_bit[n] >= 0) {
				if (mode == Internal)
					return kNone;
				if (mode == Through)
					return 0;
				auto it = arrival.find(BitId(m.input_bit[n]));
				return it == arrival.end() ? 0 : it->second;
			}
			is_start = false;
			return kNone;
		};
		auto collect = [&](CombNode n) {
			ins.clear();
			if (cg.loop_of(n) != 0)
				return;
			bool net = cg.is_net(n);
			for (auto &arc : cg.in(n)) {
				if (arc.latched)
					continue;
				int weight = arc.copy ? 0 : net ? 1 : cg.is_net(arc.to) ? 0 : 1;
				ins.push_back({arc.to, weight});
			}
			auto it = m.child_out.find(n);
			if (it == m.child_out.end())
				return;
			for (auto &out : it->second) {
				const ModuleSeq::Inst &inst = seq->insts()[out.first];
				const ModuleDepth &child = *modules.at(inst.child);
				auto through = child.through.find(out.second);
				if (through == child.through.end())
					continue;
				const ModuleGraph &cgraph = inst.child->graph();
				for (BitId in : inst.child->comb().output_deps(out.second)) {
					RTLIL::SigBit child_in = cgraph.sigbit(in);
					auto conn = inst.cell->connections().find(child_in.wire->name);
					if (conn == inst.cell->connections().end() || child_in.offset >= conn->second.size())
						continue;
					CombNode from = seq->net_of(conn->second[child_in.offset]);
					if (from != Elab::none)
						ins.push_back({from, through->second});
				}
			}
		};
		std::vector<CombNode> stack;
		for (CombNode root = 0; root < n_nodes; root++) {
			if (state[root] != 0)
				continue;
			stack.push_back(root);
			while (!stack.empty()) {
				CombNode n = stack.back();
				bool is_start = false;
				int value = start_value(n, is_start);
				if (is_start) {
					r.depth[n] = value;
					state[n] = 2;
					stack.pop_back();
					continue;
				}
				collect(n);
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
				CombNode pred = Elab::none;
				for (auto &in : ins)
					if (state[in.from] == 2 && r.depth[in.from] > kNone / 2 && r.depth[in.from] + in.weight > best) {
						best = r.depth[in.from] + in.weight;
						pred = in.from;
					}
				// A path that starts inside a child instance.
				if (mode != Through) {
					auto it = m.child_out.find(n);
					if (it != m.child_out.end())
						for (auto &out : it->second) {
							const ModuleDepth &child = *modules.at(seq->insts()[out.first].child);
							auto internal = child.internal.find(out.second);
							if (internal != child.internal.end() && internal->second > best) {
								best = internal->second;
								pred = Elab::none;
							}
						}
					// A net nothing drives, or a constant: a path can start here.
					if (best < 0 && cg.is_net(n) && cg.in(n).empty() && m.child_out.find(n) == m.child_out.end())
						best = 0;
				}
				r.depth[n] = best;
				r.pred[n] = pred;
				state[n] = 2;
				stack.pop_back();
			}
		}
		return r;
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
	DepthAnalysis analysis(e);
	std::vector<std::unordered_map<BitId, int>> arrival(e.ctx.size());
	for (uint32_t ci = 0; ci < e.ctx.size(); ci++) {
		const ModuleSeq *seq = e.dc.instances_[ci].seq;
		const ModuleGraph &g = seq->graph();
		const CombGraph &cg = seq->comb();
		analysis.module_depth(seq);
		DepthAnalysis::Result r = analysis.compute(seq, DepthAnalysis::Instance, arrival[ci]);

		// What reaches the instances below.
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
					if (net != Elab::none && r.depth[net] > 0)
						arrival[child][cgraph.wire_base(port) + k] = r.depth[net];
				}
			}
		}
		arrival[ci].clear();

		// The endpoints: what registers capture, and the outputs of a top
		// module.  One finding per wire, on its worst bit.
		struct Worst {
			int depth = kNone;
			BitId bit = 0;
			CombNode end = Elab::none;
		};
		std::map<RTLIL::Wire *, Worst> worst;
		auto endpoint = [&](BitId bit, CombNode end) {
			if (end == Elab::none || r.depth[end] <= max_depth)
				return;
			Worst &w = worst[g.sigbit(bit).wire];
			if (r.depth[end] > w.depth)
				w = Worst{r.depth[end], bit, end};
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
		for (auto &it : worst) {
			// Walk the path back to where it starts in this instance.
			CombNode start = it.second.end;
			std::string via;
			int named = 0;
			for (int steps = 0; steps < 100000 && r.pred[start] != Elab::none; steps++) {
				start = r.pred[start];
				if (cg.is_net(start) && named < 2 && r.pred[start] != Elab::none) {
					std::string name = name_of(g, start);
					if (name.find('$') == std::string::npos && via.find(name) == std::string::npos) {
						via = name + (via.empty() ? "" : ", ") + via;
						named++;
					}
				}
			}
			std::string from = cg.is_net(start) ? e.qualified(ci, name_of(g, start)) : "a constant";
			if (cg.is_net(start) && r.depth[start] > 0)
				from += stringf(", which is already %d level%s deep", r.depth[start], r.depth[start] == 1 ? "" : "s");
			bool is_reg = !g.sigbit(it.second.bit).wire->port_output || seq->regs_driving(CombNode(g.net(it.second.bit))) != nullptr;
			e.add_finding("depth", "path", ci, it.second.bit,
				      stringf("the longest combinational path %s is %d level%s deep (limit %d); it comes from %s%s",
					      is_reg ? "into this register" : "to this output", it.second.depth, it.second.depth == 1 ? "" : "s",
					      max_depth, from, via.empty() ? "" : " and goes through " + via),
				      {"from " + from});
		}
	}
}

} // namespace checkrtl
YOSYS_NAMESPACE_END
