// checkrtl rule `sdc`: the constraint file against the clocks of the design.
//
// A constraint file names the clocks the design is timed with.  It is
// written by hand, next to the RTL, and the two drift apart: a clock is
// added to the design and not to the constraints, a port is renamed, a clock
// is removed and its `create_clock` stays.  Phase 3 has traced every clock
// of the design to its root; this rule compares those roots with the clocks
// of the file given with `-sdc`:
//
//   unconstrained   a clock root of the design that no `create_clock` /
//                   `create_generated_clock` is on: its flip-flops are not
//                   timed.  A root held constant by `set_case_analysis` is
//                   not a clock in this mode and is not reported.
//   not_a_clock     a clock of the file is on a signal of the design that
//                   clocks no flip-flop.
//
// A clock of the file whose object does not exist in the design has no
// signal to be reported on: it is a line of the `Constraints` section of
// the report, and a warning.
//
// A clock object is compared by name: `[get_ports clk]` is the top-level
// port `clk`, `[get_pins u_pll/clk_o]` the signal `clk_o` of instance
// `u_pll`, whose design name is `u_pll.clk_o`.

#include "../clock_elab.h"
#include "../constants.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

using Elab = DesignCdc::Elab;

void sdc_run(Elab &e)
{
	const checkrtl_sdc::Sdc *sdc = e.dc.sdc;
	if (sdc == nullptr || e.dc.sdc_design == nullptr)
		return;
	// The clock roots of the design, with the flip-flop bits behind each.
	std::map<uint32_t, size_t> root_bits;
	for (DomainId d = 0; d < e.dc.num_domains(); d++) {
		const DesignCdc::DomainInfo &info = e.dc.domain(d);
		for (uint32_t root : info.roots)
			root_bits[root] += info.bits + info.memories;
	}
	std::map<std::string, uint32_t> root_by_name;
	for (auto &it : root_bits)
		root_by_name[e.dc.root_names_[it.first]] = it.first;

	std::set<uint32_t> constrained;
	for (auto &clock : sdc->clocks) {
		if (clock.objects.empty())
			continue; // a virtual clock
		for (auto &object : clock.objects) {
			std::vector<BitId> bits;
			std::string path, why;
			const ModuleGraph *g = find_design_object(*e.dc.sdc_design, object.name, bits, path, why);
			std::string where = stringf("%s:%d: clock %s", sdc->file, clock.line, clock.name);
			if (g == nullptr) {
				e.dc.sdc_notes.push_back(where + stringf(": `%s` is not in the design (%s)", object.name, why));
				continue;
			}
			// The instance the object is in.
			uint32_t ci = 0;
			bool found = false;
			for (uint32_t i = 0; i < e.ctx.size() && !found; i++)
				if (e.dc.instances_[i].path == path && &e.dc.instances_[i].seq->graph() == g) {
					ci = i;
					found = true;
				}
			if (!found)
				continue;
			bool clocks_something = false;
			for (BitId bit : bits) {
				// Its root as a clock: itself, or what it is a copy of.
				for (uint32_t root : e.gtrace(ci, CombNode(g->net(bit)), ModuleSeq::Trace::Clock).roots)
					if (root_bits.count(root)) {
						constrained.insert(root);
						clocks_something = true;
					}
				auto named = root_by_name.find(e.qualified(ci, Elab::bit_name(g->sigbit(bit))));
				if (named != root_by_name.end()) {
					constrained.insert(named->second);
					clocks_something = true;
				}
			}
			if (!clocks_something && !bits.empty())
				e.add_finding("sdc", "not_a_clock", ci, bits[0],
					      stringf("clock %s of the constraints (%s:%d) is on this signal, which clocks no flip-flop of the design",
						      clock.name, sdc->file, clock.line),
					      {"clock " + clock.name});
		}
	}
	for (auto &it : root_bits) {
		if (constrained.count(it.first) || it.second == 0)
			continue;
		auto site = e.dc.root_sites_[it.first];
		e.add_finding("sdc", "unconstrained", site.first, site.second,
			      stringf("clock %s of the design (%d flip-flop bit%s and memory ports) has no create_clock in %s",
				      e.dc.root_names_[it.first], int(it.second), it.second == 1 ? "" : "s", sdc->file),
			      {"clock " + e.dc.root_names_[it.first]});
	}
}

} // namespace checkrtl
YOSYS_NAMESPACE_END
