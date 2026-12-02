// checkrtl rule `power`: signals that leave a switchable power domain with
// no isolation.
//
// When a power domain is switched off, its outputs float.  Every signal that
// leaves it for logic that is still powered must go through an isolation
// cell, which clamps it to a known value.  RTLIL carries no power intent, so
// the domains come from a file, `checkrtl -power <file.json>`:
//
//   {"domains": [
//      {"name": "PD_CORE", "instances": ["u_core", "u_dbg.u_trace*"]},
//      {"name": "PD_AON",  "instances": ["u_pmu"], "switchable": false}
//    ],
//    "isolation": ["*_iso", "iso_*"]}
//
// A domain is a set of instances, given by their path from the top module
// (`*` and `?` are wildcards); everything below such an instance belongs to
// the domain, unless it is given to another one.  What is in no domain is
// the top domain, always on.  `isolation` lists the MODULES that are
// isolation cells.
//
// For every output of a switchable domain (an output port of one of its
// instances, connected outside the domain), the rule follows the wire, up
// and down the hierarchy, until it is used: by an operator, a condition, a
// register, or an output of the design.  A use inside an isolation cell is
// what should happen.  A use anywhere else outside the domain is a finding,
// `no_isolation`, on the output of the domain, naming the first such use.
//
// Not checked: that the isolation cell is itself in a domain that stays on,
// its enable, level shifters, and retention.

#include <fstream>
#include <sstream>

#include "../clock_elab.h"
#include "libs/json11/json11.hpp"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

std::string load_power_spec(const std::string &filename, PowerSpec &spec)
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
	if (!json.is_object() || !json["domains"].is_array())
		return filename + ": expected {\"domains\": [...], \"isolation\": [...]}";
	for (auto &item : json["domains"].array_items()) {
		PowerSpec::Domain domain;
		domain.name = item["name"].string_value();
		domain.switchable = item["switchable"].is_bool() ? item["switchable"].bool_value() : true;
		for (auto &pattern : item["instances"].array_items())
			domain.instances.push_back(pattern.string_value());
		if (domain.name.empty() || domain.instances.empty())
			return filename + ": a domain needs a \"name\" and \"instances\"";
		spec.domains.push_back(domain);
	}
	for (auto &pattern : json["isolation"].array_items())
		spec.isolation.push_back(pattern.string_value());
	return "";
}

namespace {
using Elab = DesignCdc::Elab;
}

void power_run(Elab &e)
{
	const PowerSpec &spec = e.dc.power;
	if (spec.domains.empty())
		return;
	size_t count = e.ctx.size();
	// The domain of every instance (-1: the top domain), and whether it is,
	// or is inside, an isolation cell.
	std::vector<int> domain(count, -1);
	std::vector<bool> isolation(count, false);
	std::vector<bool> used(spec.domains.size(), false);
	for (uint32_t ci = 0; ci < count; ci++) {
		const DesignCdc::Instance &instance = e.dc.instances_[ci];
		if (instance.parent >= 0) {
			domain[ci] = domain[instance.parent];
			isolation[ci] = isolation[instance.parent];
		}
		for (size_t d = 0; d < spec.domains.size(); d++)
			for (auto &pattern : spec.domains[d].instances)
				if (!instance.path.empty() && patmatch(pattern.c_str(), instance.path.c_str())) {
					domain[ci] = int(d);
					used[d] = true;
				}
		std::string module = module_base_name(instance.seq->graph().module());
		for (auto &pattern : spec.isolation)
			if (patmatch(pattern.c_str(), module.c_str()))
				isolation[ci] = true;
	}
	for (size_t d = 0; d < spec.domains.size(); d++)
		if (!used[d])
			log_cmd_error("checkrtl -power: no instance of the design is in domain %s.\n", spec.domains[d].name);
	auto domain_name = [&](int d) { return d < 0 ? std::string("the top domain") : "domain " + spec.domains[d].name; };

	// Port crossings, per module.
	struct Ports {
		std::unordered_map<CombNode, std::vector<std::pair<uint32_t, BitId>>> down; // net -> (child, its input port bit)
		std::unordered_map<CombNode, std::vector<BitId>> up;                        // net -> output port bits of the module
	};
	std::unordered_map<const ModuleSeq *, Ports> ports;
	auto ports_of = [&](const ModuleSeq *seq) -> const Ports & {
		auto it = ports.find(seq);
		if (it != ports.end())
			return it->second;
		Ports &p = ports[seq];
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
	};
	auto net_name = [&](uint32_t ci, CombNode n) {
		const ModuleGraph &g = e.dc.instances_[ci].seq->graph();
		RTLIL::SigBit best;
		for (BitId bit : g.net_bits(NetId(n))) {
			RTLIL::SigBit sig = g.sigbit(bit);
			if (best.wire == nullptr || (sig.wire->name.isPublic() && !best.wire->name.isPublic()))
				best = sig;
		}
		return e.qualified(ci, Elab::bit_name(best));
	};

	for (uint32_t ci = 0; ci < count; ci++) {
		const DesignCdc::Instance &instance = e.dc.instances_[ci];
		int from = domain[ci];
		// A boundary instance of a switchable domain.
		if (from < 0 || !spec.domains[from].switchable || instance.parent < 0 || domain[instance.parent] == from || isolation[ci])
			continue;
		const ModuleSeq *seq = instance.seq;
		const ModuleGraph &g = seq->graph();
		const ModuleSeq *pseq = e.dc.instances_[instance.parent].seq;
		RTLIL::Cell *cell = pseq->insts()[instance.inst].cell;
		for (auto wire : g.wires()) {
			if (!wire->port_output)
				continue;
			auto conn = cell->connections().find(wire->name);
			if (conn == cell->connections().end())
				continue;
			int bad_bits = 0, first_bit = -1;
			std::string first_use;
			for (int k = 0; k < wire->width && k < conn->second.size(); k++) {
				CombNode start = pseq->net_of(conn->second[k]);
				if (start == Elab::none)
					continue;
				// Follow the wire until something uses it.
				std::set<std::pair<uint32_t, CombNode>> seen;
				std::vector<std::pair<uint32_t, CombNode>> stack;
				auto visit = [&](uint32_t c, CombNode n) {
					if (n != Elab::none && seen.insert({c, n}).second)
						stack.push_back({c, n});
				};
				visit(uint32_t(instance.parent), start);
				std::string use;
				while (!stack.empty() && use.empty()) {
					uint32_t c = stack.back().first;
					CombNode n = stack.back().second;
					stack.pop_back();
					if (domain[c] == from || isolation[c])
						continue; // back home, or isolated
					const DesignCdc::Instance &here = e.dc.instances_[c];
					const ModuleSeq *hseq = here.seq;
					const CombGraph &cg = hseq->comb();
					bool consumed = hseq->regs_capturing(n) != nullptr;
					for (auto &arc : cg.out(n)) {
						if (arc.copy)
							visit(c, arc.to);
						// The summary of a child instance (in at one port, out at
						// another) is not a use here: the walk goes into the child.
						else if (!cg.is_net(arc.to) || ports_of(hseq).down.count(n) == 0 || !hseq->driven_by_child(arc.to))
							consumed = true;
					}
					const Ports &p = ports_of(hseq);
					auto up = p.up.find(n);
					if (up != p.up.end()) {
						if (here.parent < 0) {
							use = "output port " + net_name(c, n) + " of the design";
							break;
						}
						const ModuleSeq *above = e.dc.instances_[here.parent].seq;
						RTLIL::Cell *hcell = above->insts()[here.inst].cell;
						for (BitId out : up->second) {
							RTLIL::SigBit port = hseq->graph().sigbit(out);
							auto hconn = hcell->connections().find(port.wire->name);
							if (hconn != hcell->connections().end() && port.offset < hconn->second.size())
								visit(uint32_t(here.parent), above->net_of(hconn->second[port.offset]));
						}
					}
					auto down = p.down.find(n);
					if (down != p.down.end())
						for (auto &d : down->second) {
							int child = e.ctx[c].children[d.first];
							if (child >= 0)
								visit(uint32_t(child), CombNode(hseq->insts()[d.first].child->graph().net(d.second)));
						}
					if (consumed)
						use = net_name(c, n) + " in " + domain_name(domain[c]);
				}
				if (!use.empty()) {
					bad_bits++;
					if (first_bit < 0) {
						first_bit = k;
						first_use = use;
					}
				}
			}
			if (bad_bits == 0)
				continue;
			e.add_finding("power", "no_isolation", ci, g.wire_base(wire) + first_bit,
				      stringf("output of switchable %s is used outside it with no isolation cell (%d bit%s); first use: %s",
					      domain_name(from), bad_bits, bad_bits == 1 ? "" : "s", first_use),
				      {"used at " + first_use});
		}
	}
}

} // namespace checkrtl
YOSYS_NAMESPACE_END
