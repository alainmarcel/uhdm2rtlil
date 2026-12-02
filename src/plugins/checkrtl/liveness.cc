// checkrtl: liveness analysis.  See liveness.h.

#include "liveness.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

DesignLiveness::DesignLiveness(const DesignGraph &design)
{
	// Children first: an instance input is live when the child's port is.
	std::vector<const ModuleGraph *> order = design.bottom_up();
	for (auto graph : order)
		compute(design, *graph);
}

void DesignLiveness::compute(const DesignGraph &design, const ModuleGraph &graph)
{
	size_t num_nodes = graph.nodes().size();
	std::vector<bool> &live = live_[&graph];
	live.assign(graph.num_nets(), false);
	std::vector<NetId> work;
	auto make_live = [&](NetId net) {
		if (!live[net]) {
			live[net] = true;
			work.push_back(net);
		}
	};

	// The instantiated module of each cell node, when its liveness is known.
	std::vector<const ModuleGraph *> child(num_nodes, nullptr);
	// A SINK reads its inputs for an effect of its own: its inputs are live
	// whatever happens to its outputs.  Every other node passes liveness
	// from its outputs to its inputs.
	std::vector<bool> sink(num_nodes, false), has_output(num_nodes, false);
	for (NodeId n = 0; n < num_nodes; n++) {
		const Node &node = graph.node(n);
		if (node.kind == NodeKind::Cell) {
			RTLIL::Module *type = design.design()->module(node.cell->type);
			const ModuleGraph *child_graph = type ? design.graph(type) : nullptr;
			if (child_graph != nullptr && live_.count(child_graph))
				child[n] = child_graph;
			else if (type != nullptr || !node.cell->known() || node.cell->get_bool_attribute(ID::keep))
				sink[n] = true; // a box, an unknown type, or (* keep *)
		} else if (node.kind == NodeKind::Process) {
			for (auto sync : node.process->syncs)
				if (sync->type == RTLIL::SyncType::STi || !sync->mem_write_actions.empty())
					sink[n] = true; // an initial block, or a memory write
		}
	}

	// Inputs of each node, as nets.
	std::vector<std::vector<NetId>> inputs(num_nodes);
	for (BitId bit = 0; bit < graph.num_bits(); bit++) {
		NetId net = graph.net(bit);
		for (auto &pin : graph.drivers(bit))
			has_output[pin.node] = true;
		for (auto &pin : graph.readers(bit)) {
			const Node &node = graph.node(pin.node);
			if (node.kind == NodeKind::ModulePort) {
				make_live(net); // read from outside the module
			} else if (child[pin.node] != nullptr) {
				// An instance input is live when the child's port bit is.
				const ModuleGraph &cg = *child[pin.node];
				RTLIL::Wire *port = cg.module()->wire(pin.port);
				if (port == nullptr || pin.offset >= port->width || is_live(cg, cg.wire_base(port) + pin.offset))
					make_live(net);
			} else {
				inputs[pin.node].push_back(net);
			}
		}
		if (graph.sigbit(bit).wire->get_bool_attribute(ID::keep))
			make_live(net);
	}
	std::vector<bool> node_live(num_nodes, false);
	auto make_node_live = [&](NodeId n) {
		if (node_live[n])
			return;
		node_live[n] = true;
		for (NetId net : inputs[n])
			make_live(net);
	};
	// A node with no output at all (an assertion, a `$display`, a memory
	// write port) exists for its effect.
	for (NodeId n = 0; n < num_nodes; n++)
		if (sink[n] || (!has_output[n] && child[n] == nullptr))
			make_node_live(n);

	while (!work.empty()) {
		NetId net = work.back();
		work.pop_back();
		for (BitId bit : graph.net_bits(net))
			for (auto &pin : graph.drivers(bit))
				if (child[pin.node] == nullptr)
					make_node_live(pin.node);
	}
}

} // namespace checkrtl
YOSYS_NAMESPACE_END
