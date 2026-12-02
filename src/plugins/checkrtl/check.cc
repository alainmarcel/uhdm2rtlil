// checkrtl: finding reporter and the list of checks.  See check.h.

#include "check.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

std::string wire_range_str(const RTLIL::Wire *wire, int lo, int hi)
{
	std::string name = wire->name.unescape();
	if (wire->width == 1 && wire->start_offset == 0)
		return name;
	auto hdl = [wire](int rtlil_index) {
		return wire->upto ? wire->start_offset + wire->width - 1 - rtlil_index : wire->start_offset + rtlil_index;
	};
	if (lo == hi)
		return stringf("%s [%d]", name, hdl(lo));
	return stringf("%s [%d:%d]", name, hdl(hi), hdl(lo));
}

void Reporter::report(Finding finding)
{
	counts_[finding.rule]++;
	std::string src = finding.wire->get_src_attribute();
	if (finding.bits == 0)
		finding.bits = finding.hi - finding.lo + 1;
	log_warning("checkrtl [%s] %s.%s: %s%s%s\n", finding.rule, finding.module->name.unescape(),
		    finding.array.empty() ? wire_range_str(finding.wire, finding.lo, finding.hi) : finding.array, finding.text,
		    src.empty() ? "" : " at ", src);
	findings_.push_back(std::move(finding));
}

int Reporter::count(const std::string &rule) const
{
	auto it = counts_.find(rule);
	return it == counts_.end() ? 0 : it->second;
}

namespace {

std::string json_str(const std::string &s)
{
	std::string out = "\"";
	for (unsigned char c : s) {
		if (c == '"' || c == '\\')
			out += '\\', out += char(c);
		else if (c < 0x20)
			out += stringf("\\u%04x", c);
		else
			out += char(c);
	}
	return out + "\"";
}

} // namespace

void Reporter::write_json(std::ostream &out, const DesignGraph &design) const
{
	out << "{\n  \"modules\": [";
	bool first = true;
	for (auto &graph : design.modules()) {
		out << (first ? "\n" : ",\n") << "    {\"name\": " << json_str(graph->module()->name.unescape())
		    << ", \"wire_bits\": " << graph->num_bits() << ", \"nodes\": " << graph->nodes().size()
		    << ", \"unknown_direction_bits\": " << graph->num_unknown_direction_pins() << "}";
		first = false;
	}
	out << "\n  ],\n  \"findings\": [";
	first = true;
	for (auto &f : findings_) {
		RTLIL::Wire *w = f.wire;
		const char *port = w->port_input && w->port_output ? "inout" : w->port_input ? "input" : w->port_output ? "output" : "";
		out << (first ? "\n" : ",\n") << "    {\"rule\": " << json_str(f.rule) << ", \"kind\": " << json_str(f.kind)
		    << ", \"module\": " << json_str(f.module->name.unescape()) << ", \"wire\": " << json_str(w->name.unescape())
		    << ", \"public\": " << (w->name.isPublic() ? "true" : "false") << ", \"width\": " << w->width
		    << ", \"lo\": " << f.lo << ", \"hi\": " << f.hi << ", \"range\": " << json_str(wire_range_str(w, f.lo, f.hi))
		    << ", \"array\": " << json_str(f.array) << ", \"elements\": " << f.elements << ", \"bits\": " << f.bits
		    << ", \"port\": " << json_str(port) << ", \"src\": " << json_str(w->get_src_attribute()) << ", \"attrs\": [";
		bool first_attr = true;
		for (auto &attr : w->attributes) {
			out << (first_attr ? "" : ", ") << json_str(f.module->twines().unescaped_str(attr.first));
			first_attr = false;
		}
		out << "], \"pins\": [";
		for (size_t i = 0; i < f.pins.size(); i++)
			out << (i ? ", " : "") << json_str(f.pins[i]);
		out << "], \"text\": " << json_str(f.text) << "}";
		first = false;
	}
	out << "\n  ]\n}\n";
}

std::vector<std::unique_ptr<Check>> all_checks()
{
	std::vector<std::unique_ptr<Check>> checks;
	checks.push_back(make_connectivity_check());
	checks.push_back(make_comb_loop_check());
	checks.push_back(make_multi_driver_check());
	checks.push_back(make_cdc_check());
	return checks;
}

} // namespace checkrtl
YOSYS_NAMESPACE_END
