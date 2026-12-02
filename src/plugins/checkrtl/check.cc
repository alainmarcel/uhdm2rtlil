// checkrtl: finding reporter and the list of checks.  See check.h.

#include "check.h"

#include <fstream>
#include <sstream>

#include "libs/json11/json11.hpp"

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

// The rules a wire waives for itself: (* checkrtl_waive *) is every rule,
// (* checkrtl_waive = "cdc unused" *) the ones listed.
static bool waived_by_attribute(const RTLIL::Wire *wire, const std::string &rule)
{
	for (auto &attr : wire->attributes) {
		if (wire->module->twines().unescaped_str(attr.first) != "checkrtl_waive")
			continue;
		if (!(attr.second.flags & RTLIL::CONST_FLAG_STRING))
			return attr.second.as_bool();
		std::string list = attr.second.decode_string();
		if (list.empty())
			return true;
		size_t pos = 0;
		while (pos < list.size()) {
			size_t end = list.find_first_of(" ,", pos);
			if (end == std::string::npos)
				end = list.size();
			std::string word = list.substr(pos, end - pos);
			if (word == rule || word == "*")
				return true;
			pos = end + 1;
		}
	}
	return false;
}

void Reporter::report(Finding finding)
{
	if (finding.bits == 0)
		finding.bits = finding.hi - finding.lo + 1;
	std::string module = module_base_name(finding.module);
	std::string signal = finding.array.empty() ? finding.wire->name.unescape() : finding.array;
	if (waived_by_attribute(finding.wire, finding.rule)) {
		finding.waived = true;
		finding.waiver_reason = "(* checkrtl_waive *) on the signal";
	}
	for (auto &w : waivers_) {
		if (finding.waived)
			break;
		if (!patmatch(w.rule.c_str(), finding.rule.c_str()) || !patmatch(w.kind.c_str(), finding.kind.c_str()) ||
		    !patmatch(w.signal.c_str(), signal.c_str()))
			continue;
		if (!patmatch(w.module.c_str(), module.c_str()) && !patmatch(w.module.c_str(), finding.module->name.unescape().c_str()))
			continue;
		w.used++;
		finding.waived = true;
		finding.waiver_reason = w.reason;
	}
	std::string src = finding.wire->get_src_attribute();
	std::string where = stringf("%s.%s", finding.module->name.unescape(),
				    finding.array.empty() ? wire_range_str(finding.wire, finding.lo, finding.hi) : finding.array);
	if (finding.waived) {
		waived_[finding.rule]++;
		log("checkrtl [%s] waived: %s: %s (%s)\n", finding.rule, where, finding.text, finding.waiver_reason);
	} else {
		counts_[finding.rule]++;
		total_++;
		log_warning("checkrtl [%s] %s: %s%s%s\n", finding.rule, where, finding.text, src.empty() ? "" : " at ", src);
	}
	findings_.push_back(std::move(finding));
}

int Reporter::count(const std::string &rule) const
{
	auto it = counts_.find(rule);
	return it == counts_.end() ? 0 : it->second;
}

int Reporter::waived(const std::string &rule) const
{
	auto it = waived_.find(rule);
	return it == waived_.end() ? 0 : it->second;
}

std::string load_waivers(const std::string &filename, std::vector<Waiver> &waivers)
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
	const json11::Json &list = json.is_object() ? json["waivers"] : json;
	if (!list.is_array())
		return filename + ": expected a list of waivers, or {\"waivers\": [...]}";
	int index = 0;
	for (auto &item : list.array_items()) {
		index++;
		if (!item.is_object())
			return stringf("%s: waiver %d is not an object", filename, index);
		Waiver w;
		for (auto &field : item.object_items()) {
			if (!field.second.is_string())
				return stringf("%s: waiver %d: '%s' must be a string", filename, index, field.first);
			const std::string &value = field.second.string_value();
			if (field.first == "rule")
				w.rule = value;
			else if (field.first == "kind")
				w.kind = value;
			else if (field.first == "module")
				w.module = value;
			else if (field.first == "signal")
				w.signal = value;
			else if (field.first == "reason")
				w.reason = value;
			else
				return stringf("%s: waiver %d: unknown field '%s' (rule, kind, module, signal, reason)", filename, index, field.first);
		}
		if (w.reason.empty())
			return stringf("%s: waiver %d has no 'reason'", filename, index);
		waivers.push_back(w);
	}
	return "";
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

void Reporter::write_json(std::ostream &out, const DesignGraph &design, const std::set<std::string> &rules) const
{
	out << "{\n  \"rules\": [";
	bool first_rule = true;
	for (auto &rule : rules) {
		out << (first_rule ? "" : ", ") << json_str(rule);
		first_rule = false;
	}
	out << "],\n  \"modules\": [";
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
		out << "], \"waived\": " << (f.waived ? "true" : "false") << ", \"waiver\": " << json_str(f.waiver_reason)
		    << ", \"text\": " << json_str(f.text) << "}";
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
	checks.push_back(make_latch_check());
	for (auto &check : make_design_rule_checks())
		checks.push_back(std::move(check));
	return checks;
}

} // namespace checkrtl
YOSYS_NAMESPACE_END
