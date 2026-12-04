// checkrtl rule `multidriven`: a signal with more than one driver.
//
// The unit is the NET: bits joined by wire-to-wire `connect`s are one signal,
// so a driver on `\arr[3]` and another on `\arr [15:12]` collide when the two
// names are aliases.  A net is reported once, under one of its names.
//
// What counts as ONE driver:
//   * one output bit of a cell;
//   * a process, however many of its assignments target the bit.  A default
//     assignment followed by conditional ones, or an asynchronous reset next
//     to the clocked update, is one always block driving one variable;
//   * a `connect` of a constant (the same constant twice is still one);
//   * the outside world, for one bit of a module input.
//
// What does not count:
//   * an `initial` block: it gives a power-up value, it does not drive;
//   * tri-state drivers: `$tribuf`, `$_TBUF_`, a `$mux` with an all-`z` arm
//     (`en ? v : 'z` before the `tribuf` pass), a constant `z`.  Several of
//     them on one net is a bus, which is what they are for;
//   * a port of unknown direction or an inout port, of a cell or of the
//     module: it may be reading.
//
// So the findings are: two always blocks assigning the same variable, an
// always block and a continuous assignment, two continuous assignments, two
// instance outputs tied together, or anything inside the module driving one
// of its own inputs.
//
// Adjacent bits of the reported name with the same set of drivers are one
// finding.

#include <algorithm>

#include "../check.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

namespace {

struct Driver {
	NodeId node;
	Pin pin; // one pin of that node on the net, for the description
};

bool all_z(const RTLIL::SigSpec &sig)
{
	if (sig.size() == 0)
		return false;
	for (auto bit : sig)
		if (bit.wire != nullptr || bit.data != RTLIL::State::Sz)
			return false;
	return true;
}

// A driver that can let go of the net: a tri-state buffer, or the mux a
// frontend emits for `en ? value : 'z` before the `tribuf` pass has run.
bool is_tristate(const Node &node)
{
	if (node.kind != NodeKind::Cell)
		return false;
	if (node.cell->type.in(ID($tribuf), ID($_TBUF_)))
		return true;
	return node.cell->type == ID($mux) && (all_z(node.cell->getPort(ID::A)) || all_z(node.cell->getPort(ID::B)));
}

// The constant a `connect` puts on a bit.
RTLIL::State const_of(const ModuleGraph &graph, const Pin &pin)
{
	return graph.module()->connections()[graph.node(pin.node).connect_index].second[pin.offset].data;
}

// The distinct drivers of the net of `bit`, sorted by node.
std::vector<Driver> drivers_of_net(const ModuleGraph &graph, BitId bit)
{
	std::vector<Driver> drivers;
	for (BitId name : graph.net_bits(graph.net(bit)))
		for (auto &pin : graph.drivers(name)) {
			if (pin.role == PinRole::CellUnknown || pin.role == PinRole::CellInout)
				continue;
			const Node &node = graph.node(pin.node);
			if (is_tristate(node))
				continue;
			if (pin.role == PinRole::ConnectConst) {
				RTLIL::State value = const_of(graph, pin);
				if (value == RTLIL::State::Sz)
					continue; // `assign w = 'z;` drives nothing
				// The same constant twice is one driver:
				// `wire a = 1'b1; assign a = 1'b1;`
				bool repeated = false;
				for (auto &d : drivers)
					repeated = repeated || (d.pin.role == PinRole::ConnectConst && const_of(graph, d.pin) == value);
				if (repeated)
					continue;
			}
			if (node.kind == NodeKind::ModulePort && node.port->port_output)
				continue; // an inout port of the module
			// A process is one driver whatever it assigns.  Anything else is
			// one driver per bit it puts on the net: two bits of an input
			// port shorted together, or two outputs of one cell, do collide.
			bool whole_node = node.kind == NodeKind::Process;
			bool seen = false;
			for (auto &d : drivers)
				seen = seen || (d.node == pin.node && (whole_node || (d.pin.port == pin.port && d.pin.offset == pin.offset)));
			if (!seen)
				drivers.push_back({pin.node, pin});
		}
	// A scratch variable shared by several blocks: `integer i;` at module
	// level, the loop variable of four `always @(*)`.  Each combinational block writes it
	// before it reads it, so nothing outside the blocks that write it sees a
	// value, and no hardware is made of it.
	if (drivers.size() > 1) {
		bool scratch = true;
		for (auto &d : drivers) {
			const Node &node = graph.node(d.node);
			scratch = scratch && node.kind == NodeKind::Process;
			// a clocked block makes a register of it: that one is real
			if (scratch)
				for (auto sync : node.process->syncs)
					scratch = scratch && sync->type == RTLIL::SyncType::STa;
		}
		for (BitId name : graph.net_bits(graph.net(bit))) {
			// a variable the designer wrote, not a temporary of a frontend
			scratch = scratch && graph.sigbit(name).wire->name.isPublic();
			for (auto &pin : graph.readers(name)) {
				bool own = false;
				for (auto &d : drivers)
					own = own || d.node == pin.node;
				scratch = scratch && own;
			}
		}
		if (scratch)
			return {};
	}
	std::sort(drivers.begin(), drivers.end(), [](const Driver &a, const Driver &b) {
		if (a.node != b.node)
			return a.node < b.node;
		if (a.pin.port != b.pin.port)
			return a.pin.port < b.pin.port;
		return a.pin.offset < b.pin.offset;
	});
	return drivers;
}

// The name a net is reported under.  The collision is best described at the
// signal the drivers meet on, so: an output port, then a plain wire the
// designer wrote, then an input port (which is one of the drivers), and a
// generated name only when there is nothing else.
BitId reported_name(const ModuleGraph &graph, NetId net)
{
	BitId best = graph.net_bits(net)[0];
	int best_score = INT_MAX;
	for (BitId bit : graph.net_bits(net)) {
		RTLIL::Wire *wire = graph.sigbit(bit).wire;
		std::string name = wire->name.unescape();
		bool generated = !wire->name.isPublic() || name.find("$func$") != std::string::npos || name.find('[') != std::string::npos;
		int score = (wire->port_output ? 0 : wire->port_input ? 2 : 1) + (generated ? 4 : 0);
		if (score < best_score)
			best = bit, best_score = score;
	}
	return best;
}

struct MultiDriverCheck : Check {
	std::vector<Rule> rules() const override { return {{"multidriven", "a signal with more than one driver"}}; }

	void run(const CheckContext &context, const ModuleGraph &graph, Reporter &reporter) const override
	{
		if (!context.enabled.count("multidriven"))
			return;
		// For each bit that is the reported name of a multiply driven net:
		// the nodes driving it.  Empty everywhere else.
		std::vector<std::vector<Driver>> conflict(graph.num_bits());
		for (NetId net = 0; net < graph.num_nets(); net++) {
			BitId first = graph.net_bits(net)[0];
			std::vector<Driver> drivers = drivers_of_net(graph, first);
			if (drivers.size() > 1)
				conflict[reported_name(graph, net)] = std::move(drivers);
		}

		auto same = [&](BitId a, BitId b) {
			if (conflict[a].size() != conflict[b].size())
				return false;
			// Adjacent bits belong together when the same nodes drive them
			// through the same ports (bit i of each for one, bit i+1 for the
			// next).
			for (size_t i = 0; i < conflict[a].size(); i++)
				if (conflict[a][i].node != conflict[b][i].node || conflict[a][i].pin.port != conflict[b][i].pin.port)
					return false;
			return true;
		};

		for (auto wire : graph.wires()) {
			if (context.options.public_only && !wire->name.isPublic())
				continue;
			BitId base = graph.wire_base(wire);
			for (int lo = 0; lo < wire->width;) {
				int hi = lo;
				while (hi + 1 < wire->width && same(base + lo, base + hi + 1))
					hi++;
				const std::vector<Driver> &drivers = conflict[base + lo];
				if (!drivers.empty()) {
					int bits = hi - lo + 1;
					Finding f{"multidriven", "multidriven", graph.module(), wire, lo, hi, "", {}, "", 1, bits};
					std::string list;
					int limit = std::max(2, context.options.max_pins);
					for (size_t i = 0; i < drivers.size(); i++) {
						std::string text = graph.describe(drivers[i].pin);
						f.pins.push_back(text);
						if (int(i) < limit)
							list += (list.empty() ? "" : "; ") + text;
					}
					if (int(drivers.size()) > limit)
						list += stringf(" (and %d more)", int(drivers.size()) - limit);
					f.text = stringf("%s has %d drivers (%d bit%s): %s", wire->port_input && !wire->port_output ? "input port" : "signal",
							 int(drivers.size()), bits, bits == 1 ? "" : "s", list);
					reporter.report(std::move(f));
				}
				lo = hi + 1;
			}
		}
	}
};

} // namespace

std::unique_ptr<Check> make_multi_driver_check() { return std::make_unique<MultiDriverCheck>(); }

} // namespace checkrtl
YOSYS_NAMESPACE_END
