// checkrtl rule `portwidth`: a signal connected to a port of another width.
//
// `hierarchy` repairs a width mismatch on a port, with a warning, and the
// UHDM frontend repairs some itself; by the time checkrtl runs, every
// connection has the width of its port.  What is left is the shape of the
// repair, and the rule recognises it:
//
//   output  the upper bits of an output port go to a nameless wire that
//           nothing reads, and the lower bits are exactly one whole wire:
//           the port is wider than the signal, and its upper bits are lost.
//   input   the upper bits of an input port are constant zeros (or copies of
//           the sign bit of a signed signal), and the lower bits are exactly
//           one whole wire: the signal is narrower than the port.  An
//           explicit `{4'b0, n}` in the source has the same shape, and is
//           reported too: RTLIL cannot tell them apart.
//
// The UHDM frontend says what it repaired, and then nothing is guessed: a
// module it read carries `uhdm_ports_marked`, and an instance cell lists
// the ports whose actual had another width in `uhdm_port_resized`
// ("<port>:<width of the actual> ...").  In such a module only the listed
// ports are reported, an explicit `{4'b0, n}` or a cast is not, and a signal
// WIDER than the port is reported too (kind `truncated`).
//
// Without that mark, a signal WIDER than the port is cut to its lower bits, which looks like an
// ordinary part select and is not recognised here; the bits that were cut
// off show up as `unused` (input) or `undriven` (output) when nothing else
// uses or drives them.

#include "../check.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

namespace {

struct PortWidthCheck : Check {
	std::vector<Rule> rules() const override { return {{"portwidth", "a signal connected to a wider port"}}; }

	void run(const CheckContext &context, const ModuleGraph &graph, Reporter &reporter) const override
	{
		if (!context.enabled.count("portwidth"))
			return;
		RTLIL::Module *module = graph.module();
		bool marked = false;
		for (auto &attr : module->attributes)
			marked = marked || module->twines().unescaped_str(attr.first) == "uhdm_ports_marked";
		// The wire whose `n` bits are the lower bits of the connection.
		auto narrow_wire = [&](RTLIL::Wire *port, const RTLIL::SigSpec &sig, int n) -> RTLIL::Wire * {
			RTLIL::Wire *narrow = nullptr;
			if (n <= 0 || n > sig.size() || sig[0].wire == nullptr)
				return nullptr;
			if (port->port_output) {
				for (BitId name : graph.net_bits(graph.net(graph.bit_id(sig[0])))) {
					RTLIL::SigBit bit = graph.sigbit(name);
					if (bit.offset != 0 || bit.wire->width != n)
						continue;
					bool whole = true;
					for (int k = 1; k < n && whole; k++)
						whole = sig[k].wire != nullptr &&
							graph.net(graph.bit_id(sig[k])) == graph.net(graph.bit_id(RTLIL::SigBit(bit.wire, k)));
					if (whole && (narrow == nullptr || bit.wire->name.isPublic()))
						narrow = bit.wire;
				}
			} else {
				narrow = sig[0].wire;
				for (int k = 0; k < n && narrow != nullptr; k++)
					if (sig[k] != RTLIL::SigBit(narrow, k))
						narrow = nullptr;
				if (narrow != nullptr && narrow->width != n)
					narrow = nullptr;
			}
			return narrow;
		};
		// `n`: the width of the signal; `width`: of the port.
		auto report = [&](RTLIL::Cell *cell, RTLIL::Wire *port, RTLIL::Wire *wire, int n, int width) {
			std::string pin = cell->name.unescape() + "." + port->name.unescape();
			bool output = port->port_output;
			int shown = wire != nullptr ? std::min(n, wire->width) : n;
			Finding f{"portwidth", n > width ? "truncated" : output ? "output" : "input", module, wire, 0, shown - 1, "", {pin}, wire == nullptr ? pin : "", 1, shown};
			int diff = n > width ? n - width : width - n;
			const char *s = diff == 1 ? "" : "s";
			if (n > width && output)
				f.text = stringf("%d bits wide, connected to the %d-bit output port %s: its upper %d bit%s %s not driven by the port", n, width,
						 pin, diff, s, diff == 1 ? "is" : "are");
			else if (n > width)
				f.text = stringf("%d bits wide, connected to the %d-bit input port %s: its upper %d bit%s %s not reach the port", n, width, pin,
						 diff, s, diff == 1 ? "does" : "do");
			else if (output)
				f.text = stringf("%d bit%s wide, connected to the %d-bit output port %s: the upper %d bit%s of the port are lost", n,
						 n == 1 ? "" : "s", width, pin, diff, s);
			else
				f.text = stringf("%d bit%s wide, connected to the %d-bit input port %s: extended by %d bit%s", n, n == 1 ? "" : "s", width,
						 pin, diff, s);
			reporter.report(std::move(f));
		};
		for (auto cell : module->cells()) {
			RTLIL::Module *child = module->design->module(cell->type);
			if (child == nullptr)
				continue;
			if (marked) {
				// What the frontend repaired, as it says it.
				std::string list;
				for (auto &attr : cell->attributes)
					if (module->twines().unescaped_str(attr.first) == "uhdm_port_resized")
						list = attr.second.decode_string();
				for (size_t pos = 0; pos < list.size();) {
					size_t end = list.find(' ', pos);
					if (end == std::string::npos)
						end = list.size();
					std::string entry = list.substr(pos, end - pos);
					pos = end + 1;
					size_t colon = entry.rfind(':');
					if (colon == std::string::npos || colon == 0)
						continue;
					int n = atoi(entry.c_str() + colon + 1);
					std::string name = entry.substr(0, colon);
					for (auto &conn : cell->connections()) {
						RTLIL::Wire *port = child->wire(conn.first);
						if (port == nullptr || port->port_input == port->port_output || n <= 0 || n == port->width ||
						    module->twines().unescaped_str(conn.first) != name)
							continue;
						const RTLIL::SigSpec &sig = conn.second;
						RTLIL::Wire *wire = nullptr;
						if (n < port->width)
							wire = narrow_wire(port, sig, n);
						else if (sig.size() > 0 && sig[0].wire != nullptr && sig[0].offset == 0 && sig[0].wire->width == n)
							wire = sig[0].wire; // cut to its lower bits
						// A constant cut to the port (`.n(10)`, an unsized
						// literal is 32 bits or more): not a finding.
						if (n > port->width && sig.is_fully_const())
							continue;
						// An expression or a constant: the finding names the pin.
						if (wire != nullptr && !wire->name.isPublic())
							wire = nullptr;
						report(cell, port, wire, n, port->width);
					}
				}
				continue;
			}
			for (auto &conn : cell->connections()) {
				RTLIL::Wire *port = child->wire(conn.first);
				const RTLIL::SigSpec &sig = conn.second;
				int width = sig.size();
				if (port == nullptr || port->width != width || width < 2 || port->port_input == port->port_output)
					continue;
				// How many upper bits are padding.
				int pad = 0;
				if (port->port_output) {
					auto is_scrap = [&](const RTLIL::SigBit &bit) {
						if (bit.wire == nullptr || bit.wire->name.isPublic())
							return false;
						for (BitId name : graph.net_bits(graph.net(graph.bit_id(bit))))
							if (graph.is_read(name) || graph.sigbit(name).wire->name.isPublic())
								return false;
						return true;
					};
					while (pad < width && is_scrap(sig[width - 1 - pad]))
						pad++;
				} else {
					while (pad < width && sig[width - 1 - pad] == RTLIL::SigBit(RTLIL::State::S0))
						pad++;
					// sign extension of a signed wire
					if (pad == 0) {
						int n = width - 1;
						while (n > 0 && sig[n - 1] == sig[width - 1])
							n--;
						RTLIL::SigBit msb = sig[width - 1];
						if (n + 1 < width && msb.wire != nullptr && msb.wire->is_signed && msb.offset == msb.wire->width - 1 &&
						    msb.wire->width == n + 1)
							pad = width - n - 1;
					}
				}
				int n = width - pad;
				if (pad == 0 || n == 0)
					continue;
				// The lower bits: one whole wire of exactly that width?
				RTLIL::Wire *narrow = narrow_wire(port, sig, n);
				if (narrow == nullptr)
					continue;
				report(cell, port, narrow, n, width);
			}
		}
	}
};

} // namespace

std::unique_ptr<Check> make_portwidth_check() { return std::make_unique<PortWidthCheck>(); }

} // namespace checkrtl
YOSYS_NAMESPACE_END
