// checkrtl rules `undriven`, `initonly` and `unused`.
//
// The analysis works on NETS: the bits joined by wire-to-wire `connect`s are
// names of one signal.
//
// A net with no driver at all:
//   read somewhere       undriven : a value nobody produces (an X source)
//                        initonly : same, but a bit has a power-up value (an
//                                   `init` attribute or an `initial` block)
//   not read             unused   : not connected to anything
//   It is reported ONCE, under one of its names, not once per alias.
//   undriven / initonly are reported only when the net is live (liveness.h):
//   its value can reach an output, a register, an assertion.  One that only
//   feeds unused logic is shown by `-all`, as kind `undriven_dead`.
//
// A net with a driver: the names are walked outward from the driven one.  A
// name is `unused` when nothing reads it or any name further from the driver.
// So in `assign u = sig;` an unread `u` is reported, even though `sig` is read
// elsewhere; and an array element that is only a view of a flat array
// (`connect \arr[3] \arr [15:12]`) is fine as long as either name is read.
//
// A module input counts as driven (from outside) and a module output as read
// (from outside), when something outside really is there: the ports of a top
// module always, the ports of any other module when at least one instance
// connects the input, or reads the net on the output.  So an output that no
// instance of the module uses is `unused`, and an input that no instance
// connects is `undriven` if the module reads it.
//
// Three things keep the `unused` rule about what the designer wrote:
//   * a variable written and then read inside one process leaves no reader in
//     RTLIL: the frontend substitutes the value at each read.  So
//       - a wire whose only drivers are combinational processes is not
//         reported (kind `unread_variable`, shown by -all): on the test suite
//         four out of five such wires are block-local intermediates;
//       - a wire driven by a clocked process is reported unless the value
//         the process puts in it is also read under a generated name.
//   * names the designer did not write are skipped: see is_generated_name().
//   * names containing `unused` are skipped (the Verilator convention), and so
//     are wires marked (* keep *).  A signal copied into such a name
//     (`assign unused_x = x;`) counts as used.
//   `-all` turns the last two off.
//
// Adjacent bits of a wire in the same class are one finding (`\bus [7:4]`),
// and whole element wires of one unpacked array (`\mem[0]`, `\mem[1]` ...) in
// the same class are one finding for the array.

#include <algorithm>
#include <map>
#include <unordered_map>
#include <unordered_set>

#include "../check.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

namespace {

enum class BitClass : uint8_t { Fine, Undriven, InitOnly, UndrivenDead, InitOnlyDead, Unused, UnreadVariable, Unconnected };

bool is_named_unused(const RTLIL::Wire *wire)
{
	std::string name = wire->name.unescape();
	std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
	return name.find("unused") != std::string::npos;
}

// `mem[12][3]` -> base `mem`, indices {12, 3}.  False for a name with no
// trailing `[number]`.
bool split_element_name(const std::string &name, std::string &base, std::vector<int> &indices)
{
	size_t end = name.size();
	indices.clear();
	while (end > 0 && name[end - 1] == ']') {
		size_t open = name.rfind('[', end - 1);
		if (open == std::string::npos || open + 1 >= end - 1)
			break;
		bool digits = true;
		for (size_t i = open + 1; i < end - 1; i++)
			digits = digits && isdigit((unsigned char)name[i]);
		if (!digits)
			break;
		indices.insert(indices.begin(), atoi(name.substr(open + 1, end - open - 2).c_str()));
		end = open;
	}
	base = name.substr(0, end);
	return !indices.empty() && !base.empty();
}

// A name a frontend made up, as opposed to one the designer wrote:
//   * a private (`$`) name;
//   * a local of an inlined function (`f$func$file:line$n.x`), or one of
//     Surelog's `unnamed_object`s;
//   * `\\arr[3]` when the module also has a wire `\\arr`: uhdm2rtlil's
//     per-element view of an unpacked array it keeps as one flat wire.  The
//     flat wire is the signal; it is checked on its own.
bool is_generated_name(const RTLIL::Wire *wire)
{
	if (!wire->name.isPublic())
		return true;
	std::string name = wire->name.unescape();
	if (name.find("$func$") != std::string::npos || name.rfind("unnamed_object", 0) == 0)
		return true;
	std::string base;
	std::vector<int> indices;
	return split_element_name(name, base, indices) && wire->module->wire("\\" + base) != nullptr;
}

struct Analysis {
	const ModuleGraph &graph;
	const CheckOptions &options;
	std::vector<BitClass> cls;
	// is_generated_name() of every wire, by index in graph.wires().
	std::unordered_map<const RTLIL::Wire *, bool> generated_;

	// Port bits that nothing outside the module touches, in ANY instance of
	// it: an output no instance reads, an input no instance connects.  A top
	// module's ports are always touched (by whatever is outside the design).
	std::vector<bool> output_unread, input_unconnected;

	Analysis(const ModuleGraph &graph, const DesignGraph &design, const CheckOptions &options)
		: graph(graph), options(options), cls(graph.num_bits(), BitClass::Fine), output_unread(graph.num_bits(), false),
		  input_unconnected(graph.num_bits(), false)
	{
		find_untouched_ports(design);
		for (auto wire : graph.wires())
			generated_[wire] = is_generated_name(wire);
		for (NetId net = 0; net < graph.num_nets(); net++)
			classify_net(graph.net_bits(net));
	}

	bool generated(const RTLIL::Wire *wire) const { return generated_.at(wire); }

	void find_untouched_ports(const DesignGraph &design)
	{
		const std::vector<DesignGraph::Instance> &instances = design.instances_of(graph.module());
		if (instances.empty())
			return;
		for (auto wire : graph.wires()) {
			if (!wire->port_input && !wire->port_output)
				continue;
			BitId base = graph.wire_base(wire);
			for (int i = 0; i < wire->width; i++) {
				bool read = false, connected = false;
				for (auto &instance : instances) {
					const ModuleGraph *parent = design.graph(instance.parent);
					if (parent == nullptr) {
						read = connected = true; // instantiated from outside the checked set
						break;
					}
					if (!instance.cell->hasPort(wire->name))
						continue;
					const RTLIL::SigSpec &actual = instance.cell->getPort(wire->name);
					if (i >= actual.size())
						continue;
					connected = true;
					if (actual[i].wire == nullptr)
						continue;
					for (BitId name : parent->net_bits(parent->net(parent->bit_id(actual[i]))))
						read = read || parent->is_read(name);
				}
				output_unread[base + i] = wire->port_output && !read;
				input_unconnected[base + i] = wire->port_input && !connected;
			}
		}
	}

	// Driven / read, with the module's own ports counted only when something
	// outside the module really is on the other side.
	bool is_driven(BitId bit) const
	{
		if (!input_unconnected[bit])
			return graph.is_driven(bit);
		for (auto &pin : graph.drivers(bit))
			if (pin.role != PinRole::PortInput)
				return true;
		return false;
	}

	bool is_read(BitId bit) const
	{
		if (!output_unread[bit])
			return graph.is_read(bit);
		for (auto &pin : graph.readers(bit))
			if (pin.role != PinRole::PortOutput)
				return true;
		return false;
	}

	// Which name stands for a net that has no driver: prefer the side
	// frontends write as the source of a connect, then a port, then a name
	// the designer wrote.
	BitId representative(Range<BitId> bits) const
	{
		BitId best = bits[0];
		int best_score = INT_MAX;
		for (BitId bit : bits) {
			RTLIL::Wire *wire = graph.sigbit(bit).wire;
			bool is_lhs = false;
			for (auto &edge : graph.aliases(bit))
				is_lhs = is_lhs || edge.other_is_rhs;
			int score = (is_lhs ? 4 : 0) + (wire->port_id > 0 ? 0 : 2) + (generated(wire) ? 1 : 0);
			if (score < best_score)
				best = bit, best_score = score;
		}
		return best;
	}

	void classify_net(Range<BitId> bits)
	{
		bool driven = false, read = false, init = false;
		for (BitId bit : bits) {
			driven = driven || is_driven(bit);
			read = read || is_read(bit);
			init = init || graph.has_init(bit);
		}
		if (!driven) {
			cls[representative(bits)] = !read ? BitClass::Unconnected : init ? BitClass::InitOnly : BitClass::Undriven;
			return;
		}
		if (bits.size() == 1) {
			if (!read)
				cls[bits[0]] = BitClass::Unused;
			return;
		}
		// Walk the alias edges outward from the driven names.  `order` is a
		// breadth-first order, so going through it backwards visits every
		// name after all the names further from the driver.
		auto local = [&](BitId bit) { return size_t(std::lower_bound(bits.begin(), bits.end(), bit) - bits.begin()); };
		std::vector<int> parent(bits.size(), -2);
		std::vector<size_t> order;
		for (size_t i = 0; i < bits.size(); i++)
			if (is_driven(bits[i])) {
				parent[i] = -1;
				order.push_back(i);
			}
		for (size_t head = 0; head < order.size(); head++)
			for (auto &edge : graph.aliases(bits[order[head]])) {
				size_t next = local(edge.other);
				if (parent[next] == -2) {
					parent[next] = int(order[head]);
					order.push_back(next);
				}
			}
		std::vector<bool> used(bits.size(), false);
		for (size_t k = order.size(); k-- > 0;) {
			size_t i = order[k];
			// Copying a signal into a name that says "unused" is how a
			// designer marks it as deliberately not read: that is a use.
			if (is_read(bits[i]) || (!options.report_all && is_named_unused(graph.sigbit(bits[i]).wire)))
				used[i] = true;
			if (used[i] && parent[i] >= 0)
				used[parent[i]] = true;
		}
		// With several driven names the net cannot be oriented: the value of
		// each driver may be the one that is read.  Do not guess.
		size_t roots = 0;
		for (size_t i = 0; i < bits.size(); i++)
			roots += parent[i] == -1;
		for (size_t i = 0; i < bits.size(); i++)
			if (!used[i] && !(roots > 1 && read && parent[i] == -1))
				cls[bits[i]] = BitClass::Unused;
	}

	// True when every driver of the net of `bit` is a combinational process.
	// Such a wire is a variable of an `always_comb` / `always @*` block.  A
	// frontend substitutes the value wherever the block reads the variable
	// after writing it, so RTLIL keeps no reader for a variable that is only
	// used inside its own block: "no reader" does not mean "unused" here.
	bool is_combinational_variable(BitId bit) const
	{
		bool any = false;
		for (BitId name : graph.net_bits(graph.net(bit)))
			for (auto &pin : graph.drivers(name)) {
				const Node &node = graph.node(pin.node);
				if (node.kind != NodeKind::Process)
					return false;
				for (auto sync : node.process->syncs)
					if (sync->type == RTLIL::SyncType::STp || sync->type == RTLIL::SyncType::STn ||
					    sync->type == RTLIL::SyncType::STe)
						return false;
				any = true;
			}
		return any;
	}

	// True when the value a process copies into `bit` is also read somewhere
	// else under a generated name: the designer's variable was used, the
	// frontend just read the value before it reached the wire.
	bool value_is_forwarded(BitId bit) const
	{
		std::unordered_set<BitId> chain;
		std::vector<BitId> queue;
		for (BitId name : graph.net_bits(graph.net(bit))) {
			chain.insert(name);
			queue.push_back(name);
		}
		std::unordered_map<BitId, size_t> copies_into_chain;
		for (size_t head = 0; head < queue.size() && queue.size() < 256; head++)
			for (BitId src : graph.copy_sources(queue[head])) {
				copies_into_chain[src]++;
				if (generated(graph.sigbit(src).wire) && chain.insert(src).second)
					queue.push_back(src);
			}
		for (auto &it : copies_into_chain)
			if (generated(graph.sigbit(it.first).wire) && graph.readers(it.first).size() > it.second)
				return true;
		return false;
	}
};

// The distinct nodes attached, on one side, to any name of the nets of bits
// [lo, hi] of a wire, skipping module ports.  At most `max_pins` are
// described; `more` counts the rest.
std::vector<std::string> list_nodes(const ModuleGraph &graph, BitId base, int lo, int hi, bool drivers, int max_pins, int &more)
{
	std::vector<NodeId> seen;
	std::vector<std::string> names;
	more = 0;
	for (int i = lo; i <= hi; i++)
		for (BitId name : graph.net_bits(graph.net(base + i))) {
			PinRange pins = drivers ? graph.drivers(name) : graph.readers(name);
			for (auto &pin : pins) {
				if (graph.node(pin.node).kind == NodeKind::ModulePort)
					continue;
				if (std::find(seen.begin(), seen.end(), pin.node) != seen.end())
					continue;
				seen.push_back(pin.node);
				if (int(seen.size()) > max_pins)
					more++;
				else
					names.push_back(graph.describe(pin));
			}
		}
	return names;
}

// "a; b; c (and 4 more)"
std::string join_nodes(const std::vector<std::string> &names, int more)
{
	std::string text;
	for (auto &name : names)
		text += (text.empty() ? "" : "; ") + name;
	if (more > 0)
		text += stringf(" (and %d more)", more);
	return text;
}

// Other names of the net of `bit`, for the reader of the report.
std::string alias_note(const ModuleGraph &graph, BitId bit)
{
	std::string text;
	int count = 0;
	for (BitId name : graph.net_bits(graph.net(bit))) {
		if (name == bit)
			continue;
		if (++count <= 2)
			text += (text.empty() ? "" : ", ") + std::string(log_signal(graph.sigbit(name)));
	}
	if (count == 0)
		return "";
	return stringf(" [same net as %s%s]", text, count > 2 ? stringf(" and %d more", count - 2) : std::string());
}

// "[0-122], [124-1023]" for one-dimensional indices, the first few otherwise.
std::string index_list(std::vector<std::vector<int>> indices)
{
	std::sort(indices.begin(), indices.end());
	std::string text;
	bool flat = true;
	for (auto &index : indices)
		flat = flat && index.size() == 1;
	if (flat) {
		int shown = 0;
		for (size_t i = 0; i < indices.size();) {
			size_t j = i;
			while (j + 1 < indices.size() && indices[j + 1][0] == indices[j][0] + 1)
				j++;
			if (++shown > 6)
				return text + ", ...";
			text += (text.empty() ? "" : ", ") +
				(i == j ? stringf("[%d]", indices[i][0]) : stringf("[%d-%d]", indices[i][0], indices[j][0]));
			i = j + 1;
		}
		return text;
	}
	for (size_t i = 0; i < indices.size(); i++) {
		if (i == 6)
			return text + ", ...";
		text += text.empty() ? "" : ", ";
		for (int v : indices[i])
			text += stringf("[%d]", v);
	}
	return text;
}

struct ConnectivityCheck : Check {
	std::vector<Rule> rules() const override
	{
		return {
			{"undriven", "a signal that is read but has no driver"},
			{"initonly", "a signal that is read and has an initial value, but no driver"},
			{"unused", "a signal that is driven but never read, or not connected at all"},
		};
	}

	void run(const CheckContext &context, const ModuleGraph &graph, Reporter &reporter) const override
	{
		const std::set<std::string> &enabled = context.enabled;
		const CheckOptions &options = context.options;
		Analysis analysis(graph, context.design, options);
		std::vector<Finding> findings;

		for (auto wire : graph.wires()) {
			if (options.public_only && !wire->name.isPublic())
				continue;
			bool skip_unused = !options.report_all && (analysis.generated(wire) || is_named_unused(wire) ||
								   wire->get_bool_attribute(ID::keep));
			BitId base = graph.wire_base(wire);
			auto class_of = [&](int i) {
				BitClass cls = analysis.cls[base + i];
				bool unused = cls == BitClass::Unused || cls == BitClass::Unconnected;
				if (unused && (skip_unused || !enabled.count("unused")))
					return BitClass::Fine;
				if (cls == BitClass::Unused && analysis.is_combinational_variable(base + i))
					return options.report_all ? BitClass::UnreadVariable : BitClass::Fine;
				if (cls == BitClass::Unused && !options.report_all && analysis.value_is_forwarded(base + i))
					return BitClass::Fine;
				if (cls == BitClass::Undriven && !enabled.count("undriven"))
					return BitClass::Fine;
				if (cls == BitClass::InitOnly && !enabled.count("initonly"))
					return BitClass::Fine;
				// A missing driver matters when the value can reach
				// something observable.  If it only feeds dead logic the
				// finding is kept for -all, under its own kind.
				if ((cls == BitClass::Undriven || cls == BitClass::InitOnly) && !context.liveness.is_live(graph, base + i))
					return options.report_all ? (cls == BitClass::Undriven ? BitClass::UndrivenDead : BitClass::InitOnlyDead)
								  : BitClass::Fine;
				return cls;
			};

			for (int lo = 0; lo < wire->width;) {
				BitClass cls = class_of(lo);
				int hi = lo;
				while (hi + 1 < wire->width && class_of(hi + 1) == cls)
					hi++;
				if (cls != BitClass::Fine)
					findings.push_back(make_finding(graph, wire, base, lo, hi, cls, options));
				lo = hi + 1;
			}
		}

		for (auto &finding : group_array_elements(graph, std::move(findings)))
			reporter.report(std::move(finding));
	}

	static Finding make_finding(const ModuleGraph &graph, RTLIL::Wire *wire, BitId base, int lo, int hi, BitClass cls,
				    const CheckOptions &options)
	{
		int bits = hi - lo + 1;
		std::string width = stringf(" (%d bit%s)", bits, bits == 1 ? "" : "s");
		std::string aliases = alias_note(graph, base + lo);
		Finding f{"", "", graph.module(), wire, lo, hi, "", {}, "", 1, bits};
		int more = 0;

		switch (cls) {
		case BitClass::Fine:
			break;
		case BitClass::Undriven:
		case BitClass::InitOnly:
		case BitClass::UndrivenDead:
		case BitClass::InitOnlyDead: {
			bool init = cls == BitClass::InitOnly || cls == BitClass::InitOnlyDead;
			bool dead = cls == BitClass::UndrivenDead || cls == BitClass::InitOnlyDead;
			f.rule = init ? "initonly" : "undriven";
			f.kind = f.rule + (dead ? "_dead" : "");
			f.pins = list_nodes(graph, base, lo, hi, false, options.max_pins, more);
			const char *what = init ? (dead ? "has an initial value but no driver, and only feeds unused logic"
							: "has an initial value but no driver")
						: (dead ? "has no driver, and only feeds unused logic" : "has no driver");
			if (wire->port_input && !init) {
				// Read inside, and no instance of the module connects it.
				f.text = stringf("input port is not connected in any instance of the module%s%s%s; used by: %s", width, aliases,
						 dead ? ", and only feeds unused logic" : "", join_nodes(f.pins, more));
				break;
			}
			if (f.pins.empty())
				f.text = stringf("%s %s%s%s", wire->port_output ? "output port" : "wire", what, width, aliases);
			else
				f.text = stringf("%s %s%s%s; used by: %s", wire->port_output ? "output port" : "wire", what, width, aliases,
						 join_nodes(f.pins, more));
			break;
		}
		case BitClass::Unused:
			f.rule = f.kind = "unused";
			f.pins = list_nodes(graph, base, lo, hi, true, options.max_pins, more);
			if (wire->port_output)
				f.text = stringf("output port is not read by any instance of the module%s%s%s%s", width, aliases,
						 f.pins.empty() ? "" : "; driven by: ", join_nodes(f.pins, more));
			else if (f.pins.empty())
				f.text = stringf("%s is never used%s%s", wire->port_input ? "input port" : "wire", width, aliases);
			else
				f.text = stringf("wire is driven but never used%s%s; driven by: %s", width, aliases, join_nodes(f.pins, more));
			break;
		case BitClass::UnreadVariable:
			f.rule = "unused";
			f.kind = "unread_variable";
			f.pins = list_nodes(graph, base, lo, hi, true, options.max_pins, more);
			f.text = stringf("variable is written by a combinational process and not read outside it%s%s; "
					 "it may be read inside that process; written by: %s",
					 width, aliases, join_nodes(f.pins, more));
			break;
		case BitClass::Unconnected:
			f.rule = "unused";
			f.kind = "unconnected";
			f.text = stringf("wire is neither driven nor used%s%s", width, aliases);
			break;
		}
		return f;
	}

	// Replace the findings on whole element wires of one unpacked array, in
	// the same class, by one finding for the array.
	static std::vector<Finding> group_array_elements(const ModuleGraph &graph, std::vector<Finding> findings)
	{
		struct Group {
			std::vector<size_t> members;
			std::vector<std::vector<int>> indices;
		};
		std::map<std::pair<std::string, std::string>, Group> groups; // (kind, array) -> members
		std::string base;
		std::vector<int> indices;
		for (size_t i = 0; i < findings.size(); i++) {
			const Finding &f = findings[i];
			if (f.lo != 0 || f.hi != f.wire->width - 1 || !split_element_name(f.wire->name.unescape(), base, indices))
				continue;
			Group &group = groups[{f.kind, base}];
			group.members.push_back(i);
			group.indices.push_back(indices);
		}
		// How many element wires each array has in the module.
		std::map<std::string, int> array_size;
		for (auto wire : graph.wires())
			if (split_element_name(wire->name.unescape(), base, indices))
				array_size[base]++;

		std::vector<bool> drop(findings.size(), false);
		for (auto &it : groups) {
			Group &group = it.second;
			if (group.members.size() < 2)
				continue;
			Finding &first = findings[group.members[0]];
			int bits = 0;
			for (size_t member : group.members) {
				bits += findings[member].bits;
				drop[member] = member != group.members[0];
			}
			const char *what = first.kind == "undriven" ? "have no driver"
					   : first.kind == "undriven_dead" ? "have no driver, and only feed unused logic"
					   : first.kind == "initonly" ? "have an initial value but no driver"
					   : first.kind == "initonly_dead" ? "have an initial value but no driver, and only feed unused logic"
					   : first.kind == "unused" ? "are driven but never used"
					   : first.kind == "unread_variable" ? "are written by a combinational process and not read outside it"
					   : "are neither driven nor used";
			first.array = it.first.second;
			first.elements = int(group.members.size());
			first.bits = bits;
			first.text = stringf("%d of %d array elements %s (%d bits): %s", first.elements, array_size[first.array], what, bits,
					     index_list(group.indices));
		}
		std::vector<Finding> result;
		for (size_t i = 0; i < findings.size(); i++)
			if (!drop[i])
				result.push_back(std::move(findings[i]));
		return result;
	}
};

} // namespace

std::unique_ptr<Check> make_connectivity_check() { return std::make_unique<ConnectivityCheck>(); }

} // namespace checkrtl
YOSYS_NAMESPACE_END
