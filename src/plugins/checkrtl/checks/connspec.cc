// checkrtl rule `connspec`: connections the design must, or must not, have.
//
// Some connections are part of the specification of a chip: this interrupt
// goes to that pin of the controller, the test enable reaches every wrapper,
// nothing in the secure block reaches the debug port.  `checkrtl
// -connections <file.json>` takes a list of them and checks each one on the
// elaborated design:
//
//   {"connections": [
//     {"from": "u_timer.irq", "to": "u_intc.irq_in[3]", "expect": "direct"},
//     {"from": "scan_en",     "to": "u_core.u_alu.scan_en", "expect": "direct"},
//     {"from": "u_fifo.full", "to": "ready",               "expect": "comb"},
//     {"from": "d",           "to": "q",                   "expect": "any"},
//     {"from": "u_key.secret","to": "debug_out",           "expect": "none",
//      "reason": "key material must not be observable"}
//   ]}
//
// A name is a path of instance names from the top module, then a signal of
// that instance, then an optional bit or range: `u_a.u_b.sig`, `sig[3]`,
// `sig[7:4]`.  `expect` is one of
//
//   direct  the same wire: `to` is `from`, bit for bit, through module ports,
//           continuous assignments and plain copies only.  No logic.
//   comb    there is a combinational path from some bit of `from` to some
//           bit of `to`: no register on the way.
//   any     there is a path, through logic and registers.
//   none    there is no path at all.
//
// Findings, on the `to` signal: `missing` when an expected connection is not
// there, `forbidden` when a path exists that should not.  A name that does
// not exist in the design is an error: a specification with a typo in it
// checks nothing.

#include <fstream>
#include <sstream>

#include "../clock_elab.h"
#include "libs/json11/json11.hpp"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

std::string load_conn_specs(const std::string &filename, std::vector<ConnSpec> &specs)
{
	std::ifstream in(filename);
	if (!in)
		return "cannot read '" + filename + "'";
	std::stringstream text;
	text << in.rdbuf();
	std::string error;
	json11::Json json = json11::Json::parse(text.str(), error);
	if (!error.empty())
		return filename + ": " + error;
	const json11::Json &list = json.is_object() ? json["connections"] : json;
	if (!list.is_array())
		return filename + ": expected a list, or {\"connections\": [...]}";
	for (auto &item : list.array_items()) {
		ConnSpec spec;
		spec.from = item["from"].string_value();
		spec.to = item["to"].string_value();
		spec.expect = item["expect"].is_string() ? item["expect"].string_value() : "direct";
		spec.reason = item["reason"].string_value();
		if (spec.from.empty() || spec.to.empty())
			return filename + ": a connection needs \"from\" and \"to\"";
		if (spec.expect != "direct" && spec.expect != "comb" && spec.expect != "any" && spec.expect != "none")
			return filename + ": \"expect\" must be direct, comb, any or none, not \"" + spec.expect + "\"";
		specs.push_back(spec);
	}
	return "";
}

namespace {

using Elab = DesignCdc::Elab;

// Port crossings of one module.
struct ModulePorts {
	// net -> (child instance, input port bit of the child's module)
	std::unordered_map<CombNode, std::vector<std::pair<uint32_t, BitId>>> down;
	// net -> output port bits of this module on that net
	std::unordered_map<CombNode, std::vector<BitId>> up;
	// net -> the registers whose D (or control) it is
};

struct Point {
	uint32_t ci;
	std::vector<BitId> bits;
	std::string error;
};

struct ConnAnalysis {
	Elab &e;
	std::unordered_map<const ModuleSeq *, ModulePorts> ports;
	std::map<std::string, uint32_t> by_path;

	explicit ConnAnalysis(Elab &e) : e(e)
	{
		for (uint32_t ci = 0; ci < e.ctx.size(); ci++)
			by_path[e.dc.instances_[ci].path] = ci;
	}

	const ModulePorts &ports_of(const ModuleSeq *seq)
	{
		auto it = ports.find(seq);
		if (it != ports.end())
			return it->second;
		ModulePorts &p = ports[seq];
		const ModuleGraph &g = seq->graph();
		for (auto wire : g.wires())
			if (wire->port_output)
				for (int k = 0; k < wire->width; k++)
					p.up[CombNode(g.net(g.wire_base(wire) + k))].push_back(g.wire_base(wire) + k);
		for (uint32_t i = 0; i < seq->insts().size(); i++) {
			const ModuleSeq::Inst &inst = seq->insts()[i];
			if (inst.child == nullptr)
				continue;
			const ModuleGraph &cgraph = inst.child->graph();
			for (auto &conn : inst.cell->connections()) {
				RTLIL::Wire *port = cgraph.module()->wire(conn.first);
				if (port == nullptr || !port->port_input)
					continue;
				for (int k = 0; k < conn.second.size() && k < port->width; k++)
					if (seq->net_of(conn.second[k]) != Elab::none)
						p.down[seq->net_of(conn.second[k])].push_back({i, cgraph.wire_base(port) + k});
			}
		}
		return p;
	}

	// `u_a.u_b.sig[7:4]` -> an instance and bits of its module.
	Point resolve(const std::string &text)
	{
		Point point{0, {}, ""};
		std::string name = text;
		int hi = -1, lo = -1;
		size_t bracket = name.rfind('[');
		if (bracket != std::string::npos && name.back() == ']') {
			std::string range = name.substr(bracket + 1, name.size() - bracket - 2);
			size_t colon = range.find(':');
			bool digits = !range.empty();
			for (char c : range)
				digits = digits && (isdigit((unsigned char)c) || c == ':');
			if (digits) {
				hi = atoi(range.c_str());
				lo = colon == std::string::npos ? hi : atoi(range.substr(colon + 1).c_str());
			}
		}
		// Try every split between instance path and signal name, and the
		// name with and without its range (an array element is a wire
		// called `mem[3]`).
		for (int with_range = 0; with_range < 2; with_range++) {
			std::string full = with_range && hi >= 0 ? name.substr(0, bracket) : name;
			if (with_range && hi < 0)
				break;
			for (size_t dot = full.size();;) {
				std::string path = dot == std::string::npos || dot >= full.size() ? "" : full.substr(0, dot);
				std::string signal = path.empty() ? full : full.substr(dot + 1);
				for (auto &top : tops_and(path)) {
					const ModuleGraph &g = e.dc.instances_[top].seq->graph();
					RTLIL::Wire *wire = g.module()->wire(RTLIL::escape_id(signal));
					if (wire == nullptr)
						continue;
					point.ci = top;
					int first = 0, last = wire->width - 1;
					if (with_range) {
						first = (wire->upto ? wire->start_offset + wire->width - 1 - std::max(hi, lo) : std::min(hi, lo) - wire->start_offset);
						last = first + std::abs(hi - lo);
						if (first < 0 || last >= wire->width) {
							point.error = "'" + text + "': range outside the signal";
							return point;
						}
					}
					for (int k = first; k <= last; k++)
						point.bits.push_back(g.wire_base(wire) + k);
					return point;
				}
				if (dot == 0 || dot == std::string::npos)
					break;
				dot = full.rfind('.', dot - 1);
				if (dot == std::string::npos)
					break;
			}
		}
		point.error = "'" + text + "': no such signal in the design";
		return point;
	}

	// The instances a path can mean: the path itself, and, when the design
	// has several top modules, the path without the top module's name.
	std::vector<uint32_t> tops_and(const std::string &path)
	{
		std::vector<uint32_t> result;
		auto it = by_path.find(path);
		if (it != by_path.end())
			result.push_back(it->second);
		if (path.empty() && result.empty())
			for (uint32_t ci = 0; ci < e.ctx.size(); ci++)
				if (e.dc.instances_[ci].parent < 0)
					result.push_back(ci);
		return result;
	}

	enum Kind { Direct, Comb, Any };

	// Everything reachable from one bit.
	std::set<std::pair<uint32_t, CombNode>> reach(uint32_t ci, BitId bit, Kind kind)
	{
		std::set<std::pair<uint32_t, CombNode>> seen;
		std::vector<std::pair<uint32_t, CombNode>> stack;
		auto visit = [&](uint32_t c, CombNode n) {
			if (n != Elab::none && seen.insert({c, n}).second)
				stack.push_back({c, n});
		};
		visit(ci, CombNode(e.dc.instances_[ci].seq->graph().net(bit)));
		while (!stack.empty()) {
			uint32_t c = stack.back().first;
			CombNode n = stack.back().second;
			stack.pop_back();
			const DesignCdc::Instance &instance = e.dc.instances_[c];
			const ModuleSeq *seq = instance.seq;
			const CombGraph &cg = seq->comb();
			for (auto &arc : cg.out(n))
				if (kind != Direct || arc.copy)
					visit(c, arc.to);
			if (!cg.is_net(n))
				continue;
			const ModulePorts &p = ports_of(seq);
			auto down = p.down.find(n);
			if (down != p.down.end())
				for (auto &d : down->second) {
					int child = e.ctx[c].children[d.first];
					if (child >= 0)
						visit(uint32_t(child), CombNode(seq->insts()[d.first].child->graph().net(d.second)));
				}
			auto up = p.up.find(n);
			if (up != p.up.end() && instance.parent >= 0) {
				const ModuleSeq *pseq = e.dc.instances_[instance.parent].seq;
				RTLIL::Cell *cell = pseq->insts()[instance.inst].cell;
				for (BitId out : up->second) {
					RTLIL::SigBit port = seq->graph().sigbit(out);
					auto conn = cell->connections().find(port.wire->name);
					if (conn != cell->connections().end() && port.offset < conn->second.size())
						visit(uint32_t(instance.parent), pseq->net_of(conn->second[port.offset]));
				}
			}
			if (kind == Any)
				if (const std::vector<uint32_t> *captures = seq->regs_capturing(n))
					for (uint32_t r : *captures)
						visit(c, CombNode(seq->graph().net(seq->regs()[r].q)));
		}
		return seen;
	}
};

} // namespace

void connspec_run(Elab &e)
{
	if (e.dc.conn_specs.empty())
		return;
	ConnAnalysis analysis(e);
	for (auto &spec : e.dc.conn_specs) {
		Point from = analysis.resolve(spec.from), to = analysis.resolve(spec.to);
		if (!from.error.empty() || !to.error.empty())
			log_cmd_error("checkrtl -connections: %s.\n", from.error.empty() ? to.error : from.error);
		const ModuleGraph &tg = e.dc.instances_[to.ci].seq->graph();
		auto to_node = [&](size_t i) { return std::make_pair(to.ci, CombNode(tg.net(to.bits[i]))); };
		std::string why = spec.reason.empty() ? "" : " (" + spec.reason + ")";
		if (spec.expect == "direct") {
			if (from.bits.size() != to.bits.size()) {
				e.add_finding("connspec", "missing", to.ci, to.bits[0],
					      stringf("%s must be %s, but they are %d and %d bits wide%s", spec.to, spec.from, int(to.bits.size()),
						      int(from.bits.size()), why),
					      {"from " + spec.from});
				continue;
			}
			int missing = 0, first = -1;
			for (size_t i = 0; i < from.bits.size(); i++)
				if (!analysis.reach(from.ci, from.bits[i], ConnAnalysis::Direct).count(to_node(i))) {
					missing++;
					if (first < 0)
						first = int(i);
				}
			if (missing != 0) {
				// Say what is there instead, if anything.
				bool comb = analysis.reach(from.ci, from.bits[first], ConnAnalysis::Comb).count(to_node(first));
				e.add_finding("connspec", "missing", to.ci, to.bits[first],
					      stringf("%s must be connected directly to %s, but %s%s%s", spec.to, spec.from,
						      missing == int(from.bits.size()) ? "it is not" : stringf("%d of its %d bits are not", missing, int(from.bits.size())).c_str(),
						      comb ? ": there is logic on the way" : "", why),
					      {"from " + spec.from});
			}
			continue;
		}
		ConnAnalysis::Kind kind = spec.expect == "comb" ? ConnAnalysis::Comb : ConnAnalysis::Any;
		bool found = false;
		for (size_t i = 0; i < from.bits.size() && !found; i++) {
			auto seen = analysis.reach(from.ci, from.bits[i], kind);
			for (size_t k = 0; k < to.bits.size() && !found; k++)
				found = seen.count(to_node(k)) != 0;
		}
		if (spec.expect == "none") {
			if (found)
				e.add_finding("connspec", "forbidden", to.ci, to.bits[0],
					      stringf("%s must not be reachable from %s, but there is a path%s", spec.to, spec.from, why), {"from " + spec.from});
		} else if (!found) {
			e.add_finding("connspec", "missing", to.ci, to.bits[0],
				      stringf("there must be a %spath from %s to %s, and there is none%s", kind == ConnAnalysis::Comb ? "combinational " : "",
					      spec.from, spec.to, why),
				      {"from " + spec.from});
		}
	}
}

} // namespace checkrtl
YOSYS_NAMESPACE_END
