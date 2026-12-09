// checkrtl: constant propagation of `set_case_analysis`.  See constants.h.
#include <functional>
#include "constants.h"

#include "kernel/celltypes.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

namespace {

const uint8_t kUnknown = DesignConstants::kUnknown;

std::vector<const ModuleGraph *> top_modules(const DesignGraph &design)
{
	std::vector<const ModuleGraph *> tops;
	for (auto &graph : design.modules())
		if (design.instances_of(graph->module()).empty())
			tops.push_back(graph.get());
	return tops;
}

// The propagation inside one module.
struct ModuleEval {
	const ModuleGraph &g;
	const DesignGraph &design;
	std::vector<uint8_t> &value;
	std::vector<RTLIL::Cell *> work;
	pool<RTLIL::Cell *> queued;

	ModuleEval(const ModuleGraph &g, const DesignGraph &design, std::vector<uint8_t> &value) : g(g), design(design), value(value) {}

	uint8_t get(const RTLIL::SigBit &bit) const
	{
		if (bit.wire == nullptr)
			return bit.data == RTLIL::State::S0 ? 0 : bit.data == RTLIL::State::S1 ? 1 : kUnknown;
		return value[g.net(g.bit_id(bit))];
	}

	// Extended read of an operand: beyond its width, 0 or its sign bit.
	uint8_t get(const RTLIL::SigSpec &sig, int i, bool is_signed) const
	{
		if (i < sig.size())
			return get(sig[i]);
		return is_signed && sig.size() > 0 ? get(sig[sig.size() - 1]) : 0;
	}

	void set(NetId net, uint8_t v)
	{
		if (v == kUnknown || value[net] != kUnknown)
			return;
		value[net] = v;
		for (BitId name : g.net_bits(net))
			for (auto &pin : g.readers(name))
				if (g.node(pin.node).kind == NodeKind::Cell && queued.insert(g.node(pin.node).cell).second)
					work.push_back(g.node(pin.node).cell);
	}

	void set(const RTLIL::SigBit &bit, uint8_t v)
	{
		if (bit.wire != nullptr)
			set(g.net(g.bit_id(bit)), v);
	}

	static uint8_t and3(uint8_t a, uint8_t b) { return a == 0 || b == 0 ? 0 : a == 1 && b == 1 ? 1 : kUnknown; }
	static uint8_t or3(uint8_t a, uint8_t b) { return a == 1 || b == 1 ? 1 : a == 0 && b == 0 ? 0 : kUnknown; }
	static uint8_t not3(uint8_t a) { return a == kUnknown ? kUnknown : 1 - a; }

	uint8_t any(const RTLIL::SigSpec &sig) const
	{
		uint8_t r = 0;
		for (auto bit : sig)
			r = or3(r, get(bit));
		return r;
	}

	uint8_t all(const RTLIL::SigSpec &sig) const
	{
		uint8_t r = 1;
		for (auto bit : sig)
			r = and3(r, get(bit));
		return r;
	}

	// A one-bit result on a Y that can be wider: the other bits are 0.
	void set_bool(const RTLIL::SigSpec &y, uint8_t v)
	{
		if (v == kUnknown)
			return;
		for (int i = 0; i < y.size(); i++)
			set(y[i], i == 0 ? v : 0);
	}

	void eval(RTLIL::Cell *cell)
	{
		if (design.design()->module(cell->type) != nullptr || !cell->hasPort(ID::Y))
			return;
		const RTLIL::SigSpec &y = cell->getPort(ID::Y);
		if (cell->type == ID($mux)) {
			const RTLIL::SigSpec &a = cell->getPort(ID::A), &b = cell->getPort(ID::B);
			uint8_t s = get(cell->getPort(ID::S)[0]);
			for (int i = 0; i < y.size(); i++) {
				uint8_t va = i < a.size() ? get(a[i]) : kUnknown, vb = i < b.size() ? get(b[i]) : kUnknown;
				set(y[i], s == 0 ? va : s == 1 ? vb : va == vb ? va : kUnknown);
			}
			return;
		}
		if (cell->type.in(ID($and), ID($or), ID($xor), ID($xnor)) && cell->hasPort(ID::B)) {
			const RTLIL::SigSpec &a = cell->getPort(ID::A), &b = cell->getPort(ID::B);
			bool as = cell->getParam(ID::A_SIGNED).as_bool(), bs = cell->getParam(ID::B_SIGNED).as_bool();
			for (int i = 0; i < y.size(); i++) {
				uint8_t va = get(a, i, as), vb = get(b, i, bs), r = kUnknown;
				if (cell->type == ID($and))
					r = and3(va, vb);
				else if (cell->type == ID($or))
					r = or3(va, vb);
				else if (va != kUnknown && vb != kUnknown)
					r = cell->type == ID($xor) ? va ^ vb : 1 - (va ^ vb);
				set(y[i], r);
			}
			return;
		}
		if (cell->type == ID($not)) {
			const RTLIL::SigSpec &a = cell->getPort(ID::A);
			bool as = cell->getParam(ID::A_SIGNED).as_bool();
			for (int i = 0; i < y.size(); i++)
				set(y[i], not3(get(a, i, as)));
			return;
		}
		if (cell->type.in(ID($reduce_or), ID($reduce_bool)))
			return set_bool(y, any(cell->getPort(ID::A)));
		if (cell->type == ID($logic_not))
			return set_bool(y, not3(any(cell->getPort(ID::A))));
		if (cell->type == ID($reduce_and))
			return set_bool(y, all(cell->getPort(ID::A)));
		if (cell->type == ID($logic_and))
			return set_bool(y, and3(any(cell->getPort(ID::A)), any(cell->getPort(ID::B))));
		if (cell->type == ID($logic_or))
			return set_bool(y, or3(any(cell->getPort(ID::A)), any(cell->getPort(ID::B))));
		// Anything else that Yosys can evaluate, once every input is known.
		if (!yosys_celltypes.cell_evaluable(cell->type) || !cell->hasPort(ID::A))
			return;
		for (auto &conn : cell->connections())
			if (cell->input(conn.first) && conn.first != ID::A && conn.first != ID::B)
				return;
		auto known = [&](const RTLIL::SigSpec &sig, RTLIL::Const &out) {
			std::vector<RTLIL::State> bits;
			for (auto bit : sig) {
				uint8_t v = get(bit);
				if (v == kUnknown)
					return false;
				bits.push_back(v ? RTLIL::State::S1 : RTLIL::State::S0);
			}
			out = RTLIL::Const(bits);
			return true;
		};
		RTLIL::Const a, b;
		if (!known(cell->getPort(ID::A), a) || (cell->hasPort(ID::B) && !known(cell->getPort(ID::B), b)))
			return;
		bool error = false;
		RTLIL::Const result = CellTypes::eval(cell, a, b, &error);
		if (error)
			return;
		for (int i = 0; i < y.size() && i < result.size(); i++)
			if (result[i] == RTLIL::State::S0 || result[i] == RTLIL::State::S1)
				set(y[i], result[i] == RTLIL::State::S1);
	}

	void run()
	{
		while (!work.empty()) {
			RTLIL::Cell *cell = work.back();
			work.pop_back();
			queued.erase(cell);
			eval(cell);
		}
	}

	// The constants the RTL itself has: `assign x = 1'b0`.
	void seed_rtl_constants()
	{
		for (auto &conn : g.module()->connections())
			for (int i = 0; i < conn.first.size() && i < conn.second.size(); i++)
				if (conn.first[i].wire != nullptr && conn.second[i].wire == nullptr) {
					// ... when nothing else drives the net
					size_t drivers = 0;
					for (BitId name : g.net_bits(g.net(g.bit_id(conn.first[i]))))
						drivers += g.drivers(name).size();
					if (drivers == 1)
						set(conn.first[i], get(conn.second[i]));
				}
		// Cells with literal inputs have never been on the work list.
		for (auto cell : g.module()->cells())
			if (queued.insert(cell).second)
				work.push_back(cell);
	}
};

} // namespace

const ModuleGraph *find_design_object(const DesignGraph &design, const std::string &name, std::vector<BitId> &bits,
				      std::string &path, std::string &why)
{
	bits.clear();
	path.clear();
	std::string text = name;
	int index = -1;
	if (!text.empty() && text.back() == ']') {
		size_t open = text.rfind('[');
		if (open != std::string::npos && text.find_first_not_of("0123456789", open + 1) == text.size() - 1) {
			index = atoi(text.c_str() + open + 1);
			text.erase(open);
		}
	}
	std::vector<std::string> parts;
	for (size_t start = 0;;) {
		size_t sep = text.find_first_of("/.", start);
		parts.push_back(text.substr(start, sep == std::string::npos ? sep : sep - start));
		if (sep == std::string::npos)
			break;
		start = sep + 1;
	}
	// A name is walked from a top module.  A step is an instance (`u_a`), or
	// after `flatten` several of them in one cell or wire name
	// (`u_a.u_b`): the shortest name that is there is taken first.  The last
	// part is a signal of the module reached, or a pin of the cell before it
	// (`u_a/u_buf/O`, the way a place and route tool names it), which is the
	// net on that pin.
	auto join = [&](size_t from, size_t to) {
		std::string joined = parts[from];
		for (size_t k = from + 1; k <= to; k++)
			joined += "." + parts[k];
		return joined;
	};
	// Of the reasons a name is not found, the one from the longest part of
	// it that was found.
	std::string best_why;
	size_t best_depth = 0;
	auto reason = [&](size_t depth, const std::string &text) {
		if (best_why.empty() || depth > best_depth) {
			best_why = text;
			best_depth = depth;
		}
	};
	std::function<const ModuleGraph *(const ModuleGraph *, size_t, const std::string &)> walk =
		[&](const ModuleGraph *g, size_t at, const std::string &walked) -> const ModuleGraph * {
		std::string here = walked.empty() ? "the top module" : "`" + walked + "`";
		for (size_t to = at; to < parts.size(); to++) {
			std::string name = join(at, to);
			if (to + 1 == parts.size()) {
				RTLIL::Wire *wire = g->module()->wire(RTLIL::escape_id(name));
				if (wire == nullptr) {
					if (to == at)
						reason(at, "no signal `" + parts.back() + "` in " + here);
					continue;
				}
				int lo = 0, hi = wire->width - 1;
				if (index >= 0) {
					int offset = wire->upto ? wire->start_offset + wire->width - 1 - index : index - wire->start_offset;
					if (offset < 0 || offset >= wire->width) {
						reason(to + 1, "`" + parts.back() + "` has no bit " + std::to_string(index));
						continue;
					}
					lo = hi = offset;
				}
				for (int k = lo; k <= hi; k++)
					bits.push_back(g->wire_base(wire) + k);
				path = walked;
				return g;
			}
			RTLIL::Cell *cell = g->module()->cell(RTLIL::escape_id(name));
			if (cell == nullptr) {
				if (to == at)
					reason(at, "no instance `" + parts[at] + "` in " + here);
				continue;
			}
			RTLIL::Module *child = design.design()->module(cell->type);
			const ModuleGraph *child_graph = child ? design.graph(child) : nullptr;
			if (child_graph != nullptr)
				if (const ModuleGraph *found = walk(child_graph, to + 1, walked + (walked.empty() ? "" : ".") + name))
					return found;
			// A pin of the cell: the net connected to it, in this module.
			const RTLIL::SigSpec *pin = nullptr;
			if (to + 2 == parts.size())
				for (auto &conn : cell->connections())
					if (g->module()->twines().unescaped_str(conn.first) == parts.back())
						pin = &conn.second;
			if (pin != nullptr) {
				const RTLIL::SigSpec &sig = *pin;
				int lo = 0, hi = sig.size() - 1;
				if (index >= 0)
					lo = hi = index;
				for (int k = lo; k <= hi && k < sig.size(); k++)
					if (sig[k].wire != nullptr)
						bits.push_back(g->bit_id(sig[k]));
				if (!bits.empty()) {
					path = walked;
					return g;
				}
				reason(to + 1, "pin `" + parts.back() + "` of `" + name + "` is not connected to a signal");
			} else if (child_graph == nullptr)
				reason(to + 1, to + 2 == parts.size() ? "`" + name + "` has no pin `" + parts.back() + "`"
								      : "`" + name + "` in " + here + " is not an instance of a module of the design");
		}
		return nullptr;
	};
	for (auto top : top_modules(design)) {
		best_why.clear();
		best_depth = 0;
		if (const ModuleGraph *g = walk(top, 0, "")) {
			why.clear();
			return g;
		}
		why = best_why;
	}
	if (why.empty())
		why = "the design has no top module";
	return nullptr;
}

DesignConstants::DesignConstants(const DesignGraph &design, const checkrtl_sdc::Sdc &sdc)
{
	// --- the seeds
	struct Seed {
		BitId bit;
		uint8_t value;
	};
	std::unordered_map<const ModuleGraph *, std::vector<Seed>> seeds;
	// What already holds a bit, to tell two constants that disagree.
	std::map<std::pair<const ModuleGraph *, BitId>, std::pair<uint8_t, std::string>> held;
	for (auto &c : sdc.cases) {
		std::vector<BitId> bits;
		std::string path, why;
		const ModuleGraph *g = find_design_object(design, c.object.name, bits, path, why);
		std::string where = c.line == 0 ? stringf("-testmode %s=%d", c.object.name, int(c.value))
					   : stringf("%s:%d: set_case_analysis %d %s", sdc.file, c.line, int(c.value), c.object.name);
		if (g == nullptr) {
			notes_.push_back({c.object.name, where + ": not applied, " + why});
			continue;
		}
		if (design.instances_of(g->module()).size() > 1) {
			notes_.push_back({c.object.name, where + stringf(": not applied, its module has %d instances and a constant is kept per module",
									 int(design.instances_of(g->module()).size()))});
			continue;
		}
		for (BitId bit : bits) {
			auto before = held.emplace(std::make_pair(g, bit), std::make_pair(uint8_t(c.value), where));
			if (!before.second && before.first->second.first != uint8_t(c.value) && conflict_.empty())
				conflict_ = stringf("%s and %s hold the same signal at different values", before.first->second.second, where);
			seeds[g].push_back(Seed{bit, uint8_t(c.value)});
		}
		seeds_ += bits.size();
	}
	// --- down the hierarchy and back up, until nothing new is constant.
	// One round trip is not enough: an output of an instance that becomes
	// constant on the way UP can feed a SIBLING instance, whose input pins
	// were taken on the way down, before it was known.  OpenTitan's
	// spi_device selects its SPI clock with
	// `mubi4_test_true_strict(scanmode[i])`, where `scanmode` is the output
	// of a prim_mubi4_sync: the mode constant reached the sync and came back
	// up, but never the clock mux beside it, which kept both clocks as roots
	// and put the SPI flip-flops in the scan clock.  The values only go from
	// unknown to 0 or 1, so the loop ends.
	std::vector<const ModuleGraph *> order = design.bottom_up();
	// Per module, per input port bit: 3 = no instance seen yet, 0 / 1, or
	// kUnknown when its instances disagree.
	std::unordered_map<const ModuleGraph *, std::unordered_map<BitId, uint8_t>> pins;
	auto evaluate = [&](const ModuleGraph *g, bool first) {
		std::vector<uint8_t> &value = values_[g];
		if (first)
			value.assign(g->num_nets(), kUnknown);
		ModuleEval eval(*g, design, value);
		for (auto &seed : seeds[g])
			eval.set(g->net(seed.bit), seed.value);
		for (auto &pin : pins[g])
			if (pin.second != 3)
				eval.set(g->net(pin.first), pin.second);
		// Outputs of the instances below that are constant.
		for (auto cell : g->module()->cells()) {
			RTLIL::Module *child = design.design()->module(cell->type);
			const ModuleGraph *cg = child ? design.graph(child) : nullptr;
			auto cv = cg ? values_.find(cg) : values_.end();
			if (cv == values_.end() || cv->second.empty())
				continue;
			for (auto &conn : cell->connections()) {
				RTLIL::Wire *port = child->wire(conn.first);
				if (port == nullptr || !port->port_output)
					continue;
				for (int k = 0; k < conn.second.size() && k < port->width; k++)
					eval.set(conn.second[k], cv->second[cg->net(cg->wire_base(port) + k)]);
			}
		}
		if (first)
			eval.seed_rtl_constants();
		eval.run();
	};
	auto known = [&]() {
		size_t n = 0;
		for (auto &v : values_)
			for (uint8_t b : v.second)
				n += b != kUnknown;
		return n;
	};
	size_t before = 0;
	for (int round = 0;; round++) {
		pins.clear();
		cell_pins_.clear();
		for (auto it = order.rbegin(); it != order.rend(); ++it) {
			const ModuleGraph *g = *it;
			evaluate(g, round == 0);
			ModuleEval reader(*g, design, values_[g]);
			for (auto cell : g->module()->cells()) {
				RTLIL::Module *child = design.design()->module(cell->type);
				const ModuleGraph *cg = child ? design.graph(child) : nullptr;
				if (cg == nullptr)
					continue;
				auto &child_pins = pins[cg];
				std::vector<uint8_t> &mine = cell_pins_[cell];
				for (auto wire : cg->wires()) {
					if (!wire->port_input)
						continue;
					for (int k = 0; k < wire->width; k++) {
						uint8_t v = kUnknown;
						if (cell->hasPort(wire->name) && k < cell->getPort(wire->name).size())
							v = reader.get(cell->getPort(wire->name)[k]);
						mine.push_back(v);
						auto slot = child_pins.emplace(cg->wire_base(wire) + k, uint8_t(3)).first;
						slot->second = slot->second == 3 ? v : slot->second == v ? v : kUnknown;
					}
				}
			}
		}
		for (auto g : order)
			evaluate(g, false);
		size_t now = known();
		if (now == before)
			break;
		before = now;
	}

	for (auto it = values_.begin(); it != values_.end();) {
		size_t n = 0;
		for (uint8_t v : it->second)
			n += v != kUnknown;
		nets_ += n;
		it = n == 0 ? values_.erase(it) : std::next(it);
	}
}

} // namespace checkrtl
YOSYS_NAMESPACE_END
