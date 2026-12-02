// checkrtl: liveness analysis.  See liveness.h.

#include "liveness.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

namespace {

// What the fixpoint needs to know about one module.
struct ModuleInfo {
	const ModuleGraph *graph = nullptr;
	bool is_top = false;
	// The instantiated module of each cell node, when it is in the design.
	std::vector<const ModuleGraph *> child;
	// A SINK reads its inputs for an effect of its own: its inputs are live
	// whatever happens to its outputs.  Every other node passes liveness
	// from its outputs to its inputs.
	std::vector<bool> sink, node_live;
	// Inputs of each node, as nets (instances of design modules excepted:
	// those are handled per port).
	std::vector<std::vector<NetId>> inputs;
	std::vector<bool> *live = nullptr;
};

} // namespace

DesignLiveness::DesignLiveness(const DesignGraph &design)
{
	std::unordered_map<const ModuleGraph *, ModuleInfo> infos;
	std::vector<std::pair<ModuleInfo *, NetId>> work;
	auto make_live = [&](ModuleInfo &info, NetId net) {
		if (!(*info.live)[net]) {
			(*info.live)[net] = true;
			work.push_back({&info, net});
		}
	};

	for (auto &graph_ptr : design.modules()) {
		const ModuleGraph &graph = *graph_ptr;
		ModuleInfo &info = infos[&graph];
		info.graph = &graph;
		info.is_top = design.instances_of(graph.module()).empty();
		live_[&graph].assign(graph.num_nets(), false);
		info.live = &live_[&graph];
		size_t num_nodes = graph.nodes().size();
		info.child.assign(num_nodes, nullptr);
		info.sink.assign(num_nodes, false);
		info.node_live.assign(num_nodes, false);
		info.inputs.resize(num_nodes);
		for (NodeId n = 0; n < num_nodes; n++) {
			const Node &node = graph.node(n);
			if (node.kind == NodeKind::Cell) {
				RTLIL::Module *type = design.design()->module(node.cell->type);
				const ModuleGraph *child_graph = type ? design.graph(type) : nullptr;
				if (child_graph != nullptr)
					info.child[n] = child_graph;
				else if (type != nullptr || !node.cell->known() || node.cell->get_bool_attribute(ID::keep))
					info.sink[n] = true; // a box, an unknown type, or (* keep *)
			} else if (node.kind == NodeKind::Process) {
				for (auto sync : node.process->syncs)
					if (sync->type == RTLIL::SyncType::STi || !sync->mem_write_actions.empty())
						info.sink[n] = true; // an initial block, or a memory write
			}
		}
	}

	auto make_node_live = [&](ModuleInfo &info, NodeId n) {
		if (info.node_live[n])
			return;
		info.node_live[n] = true;
		for (NetId net : info.inputs[n])
			make_live(info, net);
	};

	for (auto &graph_ptr : design.modules()) {
		const ModuleGraph &graph = *graph_ptr;
		ModuleInfo &info = infos[&graph];
		std::vector<bool> has_output(graph.nodes().size(), false);
		// A top module with no output at all is a testbench: nothing would be
		// observable, and every check that asks "does it matter" would be
		// vacuous.  What its instances produce is then taken as observed.
		bool testbench = info.is_top;
		for (auto wire : graph.wires())
			testbench = testbench && !wire->port_output;
		for (BitId bit = 0; bit < graph.num_bits(); bit++) {
			NetId net = graph.net(bit);
			for (auto &pin : graph.drivers(bit)) {
				has_output[pin.node] = true;
				if (testbench && info.child[pin.node] != nullptr)
					make_live(info, net);
			}
			for (auto &pin : graph.readers(bit)) {
				const Node &node = graph.node(pin.node);
				if (node.kind == NodeKind::ModulePort) {
					if (info.is_top)
						make_live(info, net); // read from outside the design
				} else if (info.child[pin.node] == nullptr) {
					info.inputs[pin.node].push_back(net);
				}
			}
			if (graph.sigbit(bit).wire->get_bool_attribute(ID::keep))
				make_live(info, net);
		}
		// A node with no output at all (an assertion, a `$display`, a memory
		// write port) exists for its effect.
		for (NodeId n = 0; n < graph.nodes().size(); n++)
			if (info.sink[n] || (!has_output[n] && info.child[n] == nullptr))
				make_node_live(info, n);
	}

	while (!work.empty()) {
		ModuleInfo &info = *work.back().first;
		NetId net = work.back().second;
		work.pop_back();
		const ModuleGraph &graph = *info.graph;
		for (BitId bit : graph.net_bits(net)) {
			// Whatever drives a live net is live ...
			for (auto &pin : graph.drivers(bit)) {
				const ModuleGraph *child = info.child[pin.node];
				if (child == nullptr) {
					make_node_live(info, pin.node);
					continue;
				}
				// ... and when that is an instance output, the port is live
				// inside the instantiated module.
				RTLIL::Wire *port = child->module()->wire(pin.port);
				if (port != nullptr && pin.offset < port->width)
					make_live(infos[child], child->net(child->wire_base(port) + pin.offset));
			}
			// A live input port makes the net connected to it live in every
			// instance of the module.
			RTLIL::SigBit sig = graph.sigbit(bit);
			if (!sig.wire->port_input)
				continue;
			for (auto &instance : design.instances_of(graph.module())) {
				if (!instance.cell->hasPort(sig.wire->name))
					continue;
				const RTLIL::SigSpec &actual = instance.cell->getPort(sig.wire->name);
				if (sig.offset >= actual.size() || actual[sig.offset].wire == nullptr)
					continue;
				const ModuleGraph *parent = design.graph(instance.parent);
				if (parent != nullptr)
					make_live(infos[parent], parent->net(parent->bit_id(actual[sig.offset])));
			}
		}
	}
}

} // namespace checkrtl
YOSYS_NAMESPACE_END
