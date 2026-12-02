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
// A signal WIDER than the port is cut to its lower bits, which looks like an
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
		for (auto cell : module->cells()) {
			RTLIL::Module *child = module->design->module(cell->type);
			if (child == nullptr)
				continue;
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
				RTLIL::Wire *narrow = nullptr;
				if (port->port_output) {
					if (sig[0].wire == nullptr)
						continue;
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
				if (narrow == nullptr)
					continue;
				std::string pin = cell->name.unescape() + "." + port->name.unescape();
				bool output = port->port_output;
				Finding f{"portwidth", output ? "output" : "input", module, narrow, 0, n - 1, "", {pin}, "", 1, n};
				if (output)
					f.text = stringf("%d bit%s wide, connected to the %d-bit output port %s: the upper %d bit%s of the port are lost", n,
							 n == 1 ? "" : "s", width, pin, pad, pad == 1 ? "" : "s");
				else
					f.text = stringf("%d bit%s wide, connected to the %d-bit input port %s: extended by %d bit%s", n, n == 1 ? "" : "s", width,
							 pin, pad, pad == 1 ? "" : "s");
				reporter.report(std::move(f));
			}
		}
	}
};

} // namespace

std::unique_ptr<Check> make_portwidth_check() { return std::make_unique<PortWidthCheck>(); }

} // namespace checkrtl
YOSYS_NAMESPACE_END
