// checkrtl rule `tristate`: tri-state drivers.
//
// `multidriven` leaves tri-state drivers alone: several of them on one net is
// a bus.  This rule looks at what they are doing there.
//
//   contention  a net has two or more tri-state drivers whose enables are not
//               known to be exclusive: when two of them drive at once, the
//               bus is shorted.  Enables are known to be exclusive when they
//               are one signal and its inverse (`en` / `!en`), or the same
//               signal compared with two different constants (`sel == 0`,
//               `sel == 1`).  Anything else is reported, with the enables.
//   internal    a tri-state driver on a net that is not a port of its module.
//               Tri-states exist at the pads; an internal one is turned into
//               a multiplexer by synthesis, or rejected, depending on the
//               target, and `z` does not behave like either in simulation.
//
// A tri-state driver is a `$tribuf` / `$_TBUF_`, or the `$mux` with an all-`z`
// arm that a frontend emits for `en ? value : 'z`.  A `z` assigned inside an
// always block is not recognised.

#include <map>
#include <set>

#include "../check.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

namespace {

bool all_z(const RTLIL::SigSpec &sig)
{
	if (sig.size() == 0)
		return false;
	for (auto bit : sig)
		if (bit.wire != nullptr || bit.data != RTLIL::State::Sz)
			return false;
	return true;
}

// The enable of a tri-state driver: the driver is on when `bit` is `on`.
struct Enable {
	RTLIL::SigBit bit;
	bool on = true;
};

bool tristate_enable(RTLIL::Cell *cell, Enable &enable)
{
	if (cell->type.in(ID($tribuf), ID($_TBUF_))) {
		enable.bit = cell->getPort(cell->type == ID($tribuf) ? ID::EN : ID::E)[0];
		enable.on = true;
		return true;
	}
	if (cell->type != ID($mux))
		return false;
	bool z_a = all_z(cell->getPort(ID::A)), z_b = all_z(cell->getPort(ID::B));
	if (z_a == z_b)
		return false;
	enable.bit = cell->getPort(ID::S)[0];
	enable.on = z_a; // Y = S ? B : A
	return true;
}

struct TristateCheck : Check {
	std::vector<Rule> rules() const override { return {{"tristate", "tri-state drivers that can fight, or that are not at a port"}}; }

	void run(const CheckContext &context, const ModuleGraph &graph, Reporter &reporter) const override
	{
		if (!context.enabled.count("tristate"))
			return;
		RTLIL::Module *module = graph.module();
		// The cell that computes each net, to look through inverters and
		// comparisons.
		std::map<NetId, RTLIL::Cell *> computed_by;
		bool any = false;
		Enable scratch;
		for (auto cell : module->cells()) {
			any = any || tristate_enable(cell, scratch);
			if (cell->type.in(ID($not), ID($logic_not), ID($eq), ID($_NOT_)) && cell->getPort(ID::Y)[0].wire != nullptr)
				computed_by[graph.net(graph.bit_id(cell->getPort(ID::Y)[0]))] = cell;
		}
		if (!any)
			return;
		auto net_of = [&](const RTLIL::SigBit &bit) { return bit.wire ? graph.net(graph.bit_id(bit)) : NetId(-1); };
		// `!x` -> x with the polarity flipped.
		auto normalize = [&](Enable e) {
			for (int depth = 0; depth < 8 && e.bit.wire != nullptr; depth++) {
				auto it = computed_by.find(net_of(e.bit));
				if (it == computed_by.end() || it->second->type == ID($eq) || it->second->getPort(ID::A).size() != 1)
					break;
				e.bit = it->second->getPort(ID::A)[0];
				e.on = !e.on;
			}
			return e;
		};
		auto exclusive = [&](Enable a, Enable b) {
			a = normalize(a), b = normalize(b);
			if (a.bit.wire == nullptr || b.bit.wire == nullptr)
				return false;
			if (net_of(a.bit) == net_of(b.bit))
				return a.on != b.on;
			// `sel == 1` and `sel == 2`
			auto ca = computed_by.find(net_of(a.bit)), cb = computed_by.find(net_of(b.bit));
			if (!a.on || !b.on || ca == computed_by.end() || cb == computed_by.end())
				return false;
			RTLIL::Cell *ea = ca->second, *eb = cb->second;
			if (ea->type != ID($eq) || eb->type != ID($eq))
				return false;
			for (int swap_a = 0; swap_a < 2; swap_a++)
				for (int swap_b = 0; swap_b < 2; swap_b++) {
					RTLIL::SigSpec sig_a = ea->getPort(swap_a ? ID::B : ID::A), const_a = ea->getPort(swap_a ? ID::A : ID::B);
					RTLIL::SigSpec sig_b = eb->getPort(swap_b ? ID::B : ID::A), const_b = eb->getPort(swap_b ? ID::A : ID::B);
					if (!const_a.is_fully_const() || !const_b.is_fully_const() || sig_a.is_fully_const() || sig_a != sig_b)
						continue;
					if (const_a.as_const().as_int() != const_b.as_const().as_int())
						return true;
				}
			return false;
		};

		// The tri-state drivers of each net.
		struct Driver {
			RTLIL::Cell *cell;
			Enable enable;
		};
		std::map<NetId, std::vector<Driver>> drivers;
		for (auto cell : module->cells()) {
			Enable enable;
			if (!tristate_enable(cell, enable))
				continue;
			for (auto bit : cell->getPort(ID::Y))
				if (bit.wire != nullptr)
					drivers[net_of(bit)].push_back({cell, enable});
		}

		auto bit_text = [&](const RTLIL::SigBit &bit) {
			if (bit.wire == nullptr)
				return std::string("a constant");
			std::string name = bit.wire->name.unescape();
			return bit.wire->width == 1 ? name : name + stringf(" [%d]", bit.wire->start_offset + bit.offset);
		};
		for (auto wire : graph.wires()) {
			if (!wire->name.isPublic())
				continue;
			BitId base = graph.wire_base(wire);
			// The text of the finding for bit i, per kind; empty for none.
			auto finding = [&](int i, bool contention) -> std::string {
				NetId net = graph.net(base + i);
				auto it = drivers.find(net);
				if (it == drivers.end())
					return "";
				// Report a net under one name: a port if it has one, else
				// its first public name.
				BitId chosen = BitId(-1);
				bool has_port = false;
				for (BitId name : graph.net_bits(net)) {
					RTLIL::Wire *other = graph.sigbit(name).wire;
					if (!other->name.isPublic())
						continue;
					bool port = other->port_id > 0;
					if (chosen == BitId(-1) || (port && !has_port))
						chosen = name;
					has_port = has_port || port;
				}
				if (chosen != base + i)
					return "";
				if (!contention)
					return has_port ? "" : "tri-state driver on a signal that is not a port of the module";
				const std::vector<Driver> &list = it->second;
				std::set<std::string> names;
				for (size_t a = 0; a < list.size(); a++)
					for (size_t b = a + 1; b < list.size(); b++)
						if (list[a].cell != list[b].cell && !exclusive(list[a].enable, list[b].enable)) {
							names.insert((list[a].enable.on ? "" : "!") + bit_text(list[a].enable.bit));
							names.insert((list[b].enable.on ? "" : "!") + bit_text(list[b].enable.bit));
						}
				if (names.empty())
					return "";
				std::string text;
				int shown = 0;
				for (auto &name : names)
					if (++shown <= 4)
						text += (text.empty() ? "" : ", ") + name;
				if (names.size() > 4)
					text += stringf(" and %d more", int(names.size()) - 4);
				return stringf("%d tri-state drivers whose enables are not known to be exclusive: %s", int(list.size()), text);
			};
			for (int contention = 0; contention < 2; contention++)
				for (int lo = 0; lo < wire->width;) {
					std::string text = finding(lo, contention);
					int hi = lo;
					while (hi + 1 < wire->width && finding(hi + 1, contention) == text)
						hi++;
					if (!text.empty())
						reporter.report(Finding{"tristate", contention ? "contention" : "internal", module, wire, lo, hi, text, {}, "", 1, hi - lo + 1});
					lo = hi + 1;
				}
		}
	}
};

} // namespace

std::unique_ptr<Check> make_tristate_check() { return std::make_unique<TristateCheck>(); }

} // namespace checkrtl
YOSYS_NAMESPACE_END
