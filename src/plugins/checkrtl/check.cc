// checkrtl: finding reporter and the list of checks.  See check.h.

#include <chrono>
#include <cstring>
#include <fstream>
#include "check.h"
#include "clock_domains.h"

#include <algorithm>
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

// What a finding says after `prefix` in one of its pins ("source u_a.q",
// "from clock clk_a", "instance u_b"); empty when it has no such pin.
static std::string pin_value(const Finding &finding, const std::vector<const char *> &prefixes)
{
	for (auto &pin : finding.pins)
		for (const char *prefix : prefixes)
			if (pin.rfind(prefix, 0) == 0)
				return pin.substr(strlen(prefix));
	return "";
}

// A domain is printed `clk_main (clk_main_i)` with constraints (the name of
// the constraint file, then the root in the design) and `clk_main_i`
// without; a set of roots is `{a, b}`.  The pattern may name it any of
// these ways.  Of several domains (`clk_a, clk_b`), all must match: a waiver
// for one clock does not cover a signal that also carries another.
static bool domain_matches(const std::string &pattern, const std::string &domains)
{
	if (pattern == "*")
		return true;
	if (domains.empty())
		return false;
	if (patmatch(pattern.c_str(), domains.c_str()))
		return true;
	size_t pos = 0;
	int depth = 0;
	std::string one;
	auto matches = [&](std::string name) {
		if (patmatch(pattern.c_str(), name.c_str()))
			return true;
		size_t open = name.find(" (");
		if (open == std::string::npos || name.back() != ')')
			return false;
		return patmatch(pattern.c_str(), name.substr(0, open).c_str()) ||
		       patmatch(pattern.c_str(), name.substr(open + 2, name.size() - open - 3).c_str());
	};
	for (; pos <= domains.size(); pos++) {
		char c = pos < domains.size() ? domains[pos] : ',';
		depth += c == '{' || c == '(';
		depth -= c == '}' || c == ')';
		if (c != ',' || depth != 0) {
			one += c;
			continue;
		}
		if (!matches(one))
			return false;
		one.clear();
		while (pos + 1 < domains.size() && domains[pos + 1] == ' ')
			pos++;
	}
	return true;
}

// The register is marked as an intended clock crossing: (* ASYNC_REG = "TRUE" *),
// or the attribute named with -cdc-attr.
static bool marked_crossing(const RTLIL::Wire *wire, const std::string &name)
{
	if (name.empty())
		return false;
	for (auto &attr : wire->attributes) {
		std::string id = wire->module->twines().unescaped_str(attr.first);
		if (id.size() != name.size() || !std::equal(id.begin(), id.end(), name.begin(), [](char a, char b) { return tolower(a) == tolower(b); }))
			continue;
		if (!(attr.second.flags & RTLIL::CONST_FLAG_STRING))
			return attr.second.as_bool();
		std::string value = attr.second.decode_string();
		for (auto &ch : value)
			ch = char(tolower(ch));
		return value != "false" && value != "0" && value != "no";
	}
	return false;
}

void Reporter::report(Finding finding)
{
	std::lock_guard<std::mutex> lock(mutex_);
	if (finding.bits == 0)
		finding.bits = finding.hi - finding.lo + 1;
	std::string module = module_base_name(finding.module);
	std::string signal = finding.array.empty() ? finding.wire->name.unescape() : finding.array;
	if (finding.wire != nullptr && waived_by_attribute(finding.wire, finding.rule)) {
		finding.waived = true;
		finding.waiver_reason = "(* checkrtl_waive *) on the signal";
	}
	// A register that captures one register of another clock, straight,
	// and says so: the designer's own mark of an intended crossing.  Logic
	// that mixes clocks before the register stays a finding.  So does a
	// marked register that is seen not to be the first flop of a
	// synchronizer: nothing of its clock captures it straight.
	if (!finding.waived && finding.wire != nullptr && finding.rule == "cdc" && finding.kind == "single_flop" &&
	    std::find(finding.pins.begin(), finding.pins.end(), "no second stage") == finding.pins.end() &&
	    marked_crossing(finding.wire, cdc_attr_)) {
		finding.waived = true;
		finding.waiver_reason = "(* " + cdc_attr_ + " *) on the register: a crossing marked as intended";
	}
	for (auto &w : waivers_) {
		if (finding.waived)
			break;
		if (!patmatch(w.rule.c_str(), finding.rule.c_str()) || !patmatch(w.kind.c_str(), finding.kind.c_str()) ||
		    !patmatch(w.signal.c_str(), signal.c_str()))
			continue;
		if (!patmatch(w.module.c_str(), module.c_str()) && !patmatch(w.module.c_str(), finding.module->name.unescape().c_str()))
			continue;
		if (w.source != "*" && !patmatch(w.source.c_str(), pin_value(finding, {"source ", "bus ", "signals "}).c_str()))
			continue;
		if (w.instance != "*" && !patmatch(w.instance.c_str(), pin_value(finding, {"instance "}).c_str()))
			continue;
		if (!domain_matches(w.from, pin_value(finding, {"from clock ", "from reset "})) ||
		    !domain_matches(w.to, pin_value(finding, {"to clock ", "to reset "})))
			continue;
		w.used++;
		finding.waived = true;
		finding.waiver_reason = w.reason;
	}
	std::string src = finding.wire ? finding.wire->get_src_attribute() : std::string();
	std::string where = stringf("%s.%s", finding.module->name.unescape(),
				    finding.array.empty() ? wire_range_str(finding.wire, finding.lo, finding.hi) : finding.array);
	// Nothing is printed here: the report at the end lists every violation,
	// in a fixed order (Reporter::print).
	if (finding.waived) {
		waived_[finding.rule]++;
	} else {
		counts_[finding.rule]++;
		total_++;
	}
	findings_.push_back(std::move(finding));
}

namespace {

double now_seconds()
{
	return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// `VmRSS` / `VmHWM` of /proc/self/status, in kB; 0 where there is no /proc.
long status_kb(const char *field)
{
	std::ifstream in("/proc/self/status");
	std::string line;
	while (std::getline(in, line))
		if (line.compare(0, strlen(field), field) == 0)
			return atol(line.c_str() + strlen(field) + 1);
	return 0;
}

} // namespace

Profile &Profile::get()
{
	static Profile profile;
	return profile;
}

void Profile::start()
{
	steps_.clear();
	t0_ = last_ = now_seconds();
	last_rss_ = status_kb("VmRSS");
}

void Profile::lap(const std::string &step)
{
	double now = now_seconds();
	long rss = status_kb("VmRSS");
	auto it = std::find_if(steps_.begin(), steps_.end(), [&](const Step &s) { return s.name == step; });
	if (it == steps_.end()) {
		steps_.push_back(Step{step});
		it = steps_.end() - 1;
	}
	it->seconds += now - last_;
	it->grown_kb += rss - last_rss_;
	last_ = now;
	last_rss_ = rss;
}

void Profile::print() const
{
	log("\ncheckrtl resources: %.2f s, peak memory of the process %ld MB\n", now_seconds() - t0_, status_kb("VmHWM") / 1024);
	for (auto &step : steps_)
		if (step.seconds >= 0.005 || step.grown_kb >= 1024 || step.grown_kb <= -1024)
			log("  %-34s %8.2f s  %+7ld MB\n", step.name, step.seconds, step.grown_kb / 1024);
}

std::string readable_module_name(const RTLIL::Module *module)
{
	return readable_type_name(module->name.unescape());
}

std::string readable_type_name(const std::string &full_name)
{
	// `...$ifcfg2`: the read_uhdm name of a module specialised for the
	// interfaces connected to it; kept as a suffix of the readable name.
	std::string name = strip_variant(full_name), suffix;
	size_t variant = name.rfind("$ifcfg");
	if (variant != std::string::npos && variant + 6 < name.size() &&
	    name.find_first_not_of("0123456789", variant + 6) == std::string::npos) {
		suffix = name.substr(variant);
		name.erase(variant);
		return readable_type_name(name) + suffix;
	}
	if (name.rfind("$paramod", 0) != 0)
		return name;
	std::string rest = name.substr(8);
	if (rest.empty())
		return name;
	if (rest[0] == '$') {
		size_t slash = rest.find('\\');
		if (slash == std::string::npos)
			return name;
		return rest.substr(slash + 1) + "#(" + rest.substr(1, std::min<size_t>(8, slash - 1)) + ")";
	}
	// `\name\P=s32'0101\Q=...`
	std::vector<std::string> parts;
	for (size_t pos = 1; pos <= rest.size();) {
		size_t end = rest.find('\\', pos);
		if (end == std::string::npos)
			end = rest.size();
		parts.push_back(rest.substr(pos, end - pos));
		pos = end + 1;
	}
	if (parts.empty())
		return name;
	std::string result = parts[0] + "#(";
	for (size_t i = 1; i < parts.size(); i++) {
		// A package's worth of parameters is not a name: the first few.
		if (i > 4) {
			result += stringf(",+%d more", int(parts.size() - i));
			break;
		}
		std::string param = parts[i];
		size_t eq = param.find('=');
		std::string value = eq == std::string::npos ? "" : param.substr(eq + 1);
		size_t quote = value.find('\'');
		if (eq != std::string::npos && quote != std::string::npos) {
			// `s32'0101`: a (signed) binary constant
			bool is_signed = value[0] == 's';
			std::string bits = value.substr(quote + 1);
			bool binary = !bits.empty() && bits.find_first_not_of("01") == std::string::npos;
			if (binary && bits.size() <= 64) {
				unsigned long long n = 0;
				for (char bit : bits)
					n = (n << 1) | (unsigned long long)(bit == '1');
				if (is_signed && bits[0] == '1' && bits.size() < 64)
					value = stringf("-%llu", (1ull << bits.size()) - n);
				else
					value = stringf("%llu", n);
			} else if (bits.size() > 24) {
				value = stringf("%d'b%s...", int(bits.size()), bits.substr(0, 16));
			}
			param = param.substr(0, eq + 1) + value;
		} else if (param.size() > 40) {
			param = param.substr(0, 37) + "...";
		}
		result += (i > 1 ? "," : "") + param;
	}
	return result + ")";
}

namespace {

std::string finding_where(const Finding &f)
{
	return stringf("%s.%s", readable_module_name(f.module), f.array.empty() ? wire_range_str(f.wire, f.lo, f.hi) : f.array);
}

// `a.sv:3.1-3.9|b.sv:7.1-7.4` -> `a.sv:3.1-3.9`
std::string finding_src(const Finding &f)
{
	std::string src = f.wire ? f.wire->get_src_attribute() : std::string();
	return src.substr(0, src.find('|'));
}

// Prints `text` in lines of at most `width` columns, all indented by
// `indent` spaces.
void log_wrapped(const std::string &text, int indent, int width = 100)
{
	std::string line;
	size_t pos = 0;
	while (pos < text.size()) {
		size_t end = text.find(' ', pos);
		if (end == std::string::npos)
			end = text.size();
		std::string word = text.substr(pos, end - pos);
		if (!line.empty() && int(line.size() + 1 + word.size()) > width - indent) {
			log("%*s%s\n", indent, "", line);
			line.clear();
		}
		line += (line.empty() ? "" : " ") + word;
		pos = end + 1;
	}
	if (!line.empty())
		log("%*s%s\n", indent, "", line);
}

std::string bits_str(size_t n) { return stringf("%d flip-flop bit%s", int(n), n == 1 ? "" : "s"); }

std::string polarity_str(size_t high, size_t low)
{
	if (high && low)
		return stringf("active high on %d bits, low on %d", int(high), int(low));
	return high ? "active high" : "active low";
}

// Clock or reset domains, in the order they are listed: by name.
std::vector<DomainId> domains_by_name(const DesignCdc &cdc, bool reset)
{
	std::vector<DomainId> order;
	for (DomainId d = 0; d < cdc.num_domains(reset); d++)
		order.push_back(d);
	std::sort(order.begin(), order.end(), [&](DomainId a, DomainId b) { return cdc.domain_name(a, reset) < cdc.domain_name(b, reset); });
	return order;
}

std::vector<DesignCdc::SyncResetInfo> sync_resets_by_name(const DesignCdc &cdc)
{
	std::vector<DesignCdc::SyncResetInfo> order = cdc.sync_resets();
	std::sort(order.begin(), order.end(),
		  [](const DesignCdc::SyncResetInfo &a, const DesignCdc::SyncResetInfo &b) { return a.name < b.name; });
	return order;
}

// The findings in the order they are reported: by rule, then module, signal
// and bit, then text.
std::vector<const Finding *> sorted_findings(const std::vector<Finding> &findings)
{
	std::vector<const Finding *> sorted;
	for (auto &f : findings)
		sorted.push_back(&f);
	std::stable_sort(sorted.begin(), sorted.end(), [](const Finding *a, const Finding *b) {
		if (a->rule != b->rule)
			return a->rule < b->rule;
		std::string ma = a->module->name.unescape(), mb = b->module->name.unescape();
		if (ma != mb)
			return ma < mb;
		std::string wa = a->array.empty() ? a->wire->name.unescape() : a->array, wb = b->array.empty() ? b->wire->name.unescape() : b->array;
		if (wa != wb)
			return wa < wb;
		if (a->lo != b->lo)
			return a->lo < b->lo;
		if (a->kind != b->kind)
			return a->kind < b->kind;
		return a->text < b->text;
	});
	return sorted;
}

} // namespace

// "q [0]", "q [1]", "q [3]" -> "q [0..1]", "q [3]": one line per register
// rather than one per bit.
static std::vector<std::string> merge_bit_names(const std::set<std::string> &names)
{
	std::map<std::string, std::set<int>> by_base;
	std::vector<std::string> merged;
	for (auto &name : names) {
		size_t open = name.rfind(" [");
		if (open == std::string::npos || name.back() != ']' ||
		    name.find_first_not_of("0123456789", open + 2) != name.size() - 1)
			merged.push_back(name);
		else
			by_base[name.substr(0, open)].insert(atoi(name.c_str() + open + 2));
	}
	for (auto &it : by_base) {
		std::string ranges;
		for (auto b = it.second.begin(); b != it.second.end();) {
			int lo = *b, hi = lo;
			for (++b; b != it.second.end() && *b == hi + 1; ++b)
				hi = *b;
			ranges += (ranges.empty() ? "" : ", ") + (lo == hi ? stringf("%d", lo) : stringf("%d..%d", lo, hi));
		}
		merged.push_back(it.first + " [" + ranges + "]");
	}
	std::sort(merged.begin(), merged.end());
	return merged;
}

void Reporter::print(const std::map<std::string, std::string> &rules, const DesignCdc *cdc, int max_listed) const
{
	log("\n==== %s report ====\n", tool_);
	if (cdc != nullptr) {
		log("\nClocks: %d domain%s, %s\n", int(cdc->num_domains()), cdc->num_domains() == 1 ? "" : "s", bits_str(cdc->register_bits()));
		for (DomainId d : domains_by_name(*cdc, false)) {
			const DesignCdc::DomainInfo &info = cdc->domain(d);
			std::string detail = stringf("%d on the clock itself", int(info.bits - info.divided_bits - info.gated_bits));
			if (info.gated_bits)
				detail += stringf(", %d on a gated clock", int(info.gated_bits));
			if (info.divided_bits)
				detail += stringf(", %d on a divided clock", int(info.divided_bits));
			if (info.memories)
				detail += stringf("; %d memory write port%s", int(info.memories), info.memories == 1 ? "" : "s");
			log("  %-28s %s (%s)\n", cdc->domain_name(d), bits_str(info.bits), detail);
			for (auto &divider : merge_bit_names(info.dividers))
				log("      divided clock from register %s\n", divider);
			for (auto &enable : merge_bit_names(info.enables))
				log("      clock gate enable computed from register %s\n", enable);
			if (info.loop_bits)
				log("      %d of them have a clock that goes through a combinational loop\n", int(info.loop_bits));
		}
		if (cdc->unknown_clock_bits() > 0)
			log("  %-28s %s; 'cdc' and 'rdc' leave them out\n", "(clock not identified)", bits_str(cdc->unknown_clock_bits()));
		// Asynchronous resets are domains (the `rdc` rule works on them);
		// synchronous ones are listed with them, by the signal they come from.
		log("\nResets: %d asynchronous, %d synchronous\n", int(cdc->num_domains(true)), int(cdc->sync_resets().size()));
		for (DomainId d : domains_by_name(*cdc, true)) {
			const DesignCdc::DomainInfo &info = cdc->domain(d, true);
			log("  %-28s %s (asynchronous, %s)\n", cdc->domain_name(d, true), bits_str(info.bits),
			    polarity_str(info.high_bits, info.low_bits));
		}
		// A design has a handful of resets and can have a thousand local
		// clears (`if (start) cnt <= 0`): past a few, those are counted.
		std::vector<DesignCdc::SyncResetInfo> sync_resets = sync_resets_by_name(*cdc);
		size_t local_resets = 0, local_bits = 0;
		for (auto &info : sync_resets)
			if (info.local) {
				local_resets++;
				local_bits += info.bits;
			}
		const size_t kMaxLocalListed = 8;
		for (auto &info : sync_resets) {
			if (info.local && local_resets > kMaxLocalListed)
				continue;
			std::string detail = "synchronous, " + polarity_str(info.high_bits, info.low_bits);
			if (info.also_async_bits)
				detail += info.also_async_bits == info.bits ? std::string(info.bits == 1 ? "; it also has an asynchronous reset" : "; they also have an asynchronous reset")
									    : stringf("; %d of them also have an asynchronous reset", int(info.also_async_bits));
			log("  %-28s %s (%s)\n", info.name, bits_str(info.bits), detail);
		}
		if (local_resets > kMaxLocalListed) {
			std::vector<const DesignCdc::SyncResetInfo *> largest;
			for (auto &info : sync_resets)
				if (info.local)
					largest.push_back(&info);
			std::sort(largest.begin(), largest.end(), [](auto a, auto b) { return a->bits != b->bits ? a->bits > b->bits : a->name < b->name; });
			log("  %d synchronous clears computed from registers, %s; the largest:\n", int(local_resets), bits_str(local_bits));
			for (size_t k = 0; k < 3 && k < largest.size(); k++)
				log("      %s  %s\n", largest[k]->name, bits_str(largest[k]->bits));
		}
		if (cdc->no_reset_bits() > 0)
			log("  %-28s %s\n", "(no reset)", bits_str(cdc->no_reset_bits()));
		if (cdc->sdc != nullptr) {
			log("\nConstraints: %s\n  %s\n", cdc->sdc->file, cdc->sdc_summary);
			for (auto &note : cdc->sdc_notes)
				log("  %s\n", note);
		}
	}

	int waived_total = 0;
	for (auto &it : waived_)
		waived_total += it.second;
	std::string waived_note = waived_total ? stringf(", %d waived", waived_total) : std::string();
	log("\nViolations: %d%s\n", total_, waived_note);
	std::vector<const Finding *> sorted = sorted_findings(findings_);
	for (auto &rule : rules) {
		int shown = count(rule.first), hidden = waived(rule.first);
		if (shown + hidden == 0)
			continue;
		log("\n  %s: %s\n", rule.first, rule.second);
		int index = 0;
		for (int pass = 0; pass < 2; pass++) { // the violations, then the waived ones
			int listed = 0, left_out = 0;
			for (const Finding *f : sorted) {
				if (f->rule != rule.first || f->waived != (pass == 1))
					continue;
				if (max_listed > 0 && listed == max_listed) {
					left_out++;
					continue;
				}
				listed++;
				std::string src = finding_src(*f);
				std::string number = pass == 0 ? stringf("%3d.", ++index) : std::string("   -");
				log("  %s %s  [%s]%s%s%s\n", number, finding_where(*f), f->kind, pass == 1 ? "  WAIVED" : "", src.empty() ? "" : "  ", src);
				log_wrapped(f->text, 8);
				if (!f->source_src.empty())
					log_wrapped(stringf("from %s  %s", pin_value(*f, {"source "}), f->source_src), 8);
				if (pass == 1)
					log_wrapped("waiver: " + f->waiver_reason, 8);
			}
			if (left_out > 0)
				log("       ... and %d more%s (-max-violations %d; the JSON file has them all)\n", left_out,
				    pass == 1 ? " waived" : "", max_listed);
		}
	}
	log("\nSummary\n");
	log("  %-14s %10s %8s\n", "rule", "violations", "waived");
	std::string clean;
	for (auto &rule : rules) {
		if (count(rule.first) + waived(rule.first) == 0)
			clean += (clean.empty() ? "" : ", ") + rule.first;
		else
			log("  %-14s %10d %8d\n", rule.first, count(rule.first), waived(rule.first));
	}
	log("  %-14s %10d %8d\n", "total", total_, waived_total);
	if (!clean.empty())
		log_wrapped("no violation of: " + clean, 2);
	log("==== end of %s report ====\n\n", tool_);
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
			else if (field.first == "source")
				w.source = value;
			else if (field.first == "from")
				w.from = value;
			else if (field.first == "to")
				w.to = value;
			else if (field.first == "instance")
				w.instance = value;
			else if (field.first == "reason")
				w.reason = value;
			else
				return stringf("%s: waiver %d: unknown field '%s' (rule, kind, module, signal, source, from, to, instance, reason)",
					       filename, index, field.first);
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

const char *rule_severity(const std::string &rule)
{
	// The design does not do what is written, or a simulator and the gates
	// can disagree.
	static const std::set<std::string> errors = {
		"undriven", "multidriven", "combloop", "latch", "cdc", "rdc", "rstsync", "reconv", "cdcbus",
		"cdcpulse", "clkgate", "looppath", "rstclk", "rstglitch", "tristate", "casepragma", "connspec",
		"power", "sdc"};
	// A measure, not a defect.
	static const std::set<std::string> infos = {"testability", "dftscore"};
	if (errors.count(rule))
		return "error";
	if (infos.count(rule))
		return "info";
	return "warning";
}

std::string Reporter::severity(const std::string &rule) const
{
	auto it = severities_.find(rule);
	return it == severities_.end() ? std::string(rule_severity(rule)) : it->second;
}

void Reporter::write_json(std::ostream &out, const DesignGraph &design, const std::map<std::string, std::string> &rules,
			  const DesignCdc *cdc) const
{
	out << "{\n  \"rules\": [";
	bool first_rule = true;
	for (auto &rule : rules) {
		out << (first_rule ? "" : ", ") << json_str(rule.first);
		first_rule = false;
	}
	int waived_total = 0;
	for (auto &it : waived_)
		waived_total += it.second;
	out << "],\n  \"summary\": {\"violations\": " << total_ << ", \"waived\": " << waived_total << ", \"rules\": [";
	first_rule = true;
	for (auto &rule : rules) {
		out << (first_rule ? "\n" : ",\n") << "    {\"rule\": " << json_str(rule.first) << ", \"severity\": \"" << severity(rule.first)
		    << "\", \"description\": " << json_str(rule.second) << ", \"violations\": " << count(rule.first) << ", \"waived\": " << waived(rule.first) << "}";
		first_rule = false;
	}
	out << "\n  ]},\n";
	if (cdc != nullptr) {
		out << "  \"flip_flop_bits\": " << cdc->register_bits() << ",\n  \"clocks\": [";
		bool first_clock = true;
		for (DomainId d : domains_by_name(*cdc, false)) {
			const DesignCdc::DomainInfo &info = cdc->domain(d);
			out << (first_clock ? "\n" : ",\n") << "    {\"name\": " << json_str(cdc->domain_name(d)) << ", \"bits\": " << info.bits
			    << ", \"gated_bits\": " << info.gated_bits << ", \"divided_bits\": " << info.divided_bits
			    << ", \"loop_bits\": " << info.loop_bits << ", \"memory_write_ports\": " << info.memories << ", \"dividers\": [";
			bool first_divider = true;
			for (auto &divider : info.dividers) {
				out << (first_divider ? "" : ", ") << json_str(divider);
				first_divider = false;
			}
			out << "], \"gate_enables\": [";
			bool first_enable = true;
			for (auto &enable : info.enables) {
				out << (first_enable ? "" : ", ") << json_str(enable);
				first_enable = false;
			}
			out << "]}";
			first_clock = false;
		}
		out << "\n  ],\n  \"unknown_clock_bits\": " << cdc->unknown_clock_bits() << ",\n  \"resets\": [";
		bool first_reset = true;
		for (DomainId d : domains_by_name(*cdc, true)) {
			const DesignCdc::DomainInfo &info = cdc->domain(d, true);
			out << (first_reset ? "\n" : ",\n") << "    {\"name\": " << json_str(cdc->domain_name(d, true))
			    << ", \"type\": \"asynchronous\", \"bits\": " << info.bits << ", \"active_high_bits\": " << info.high_bits
			    << ", \"active_low_bits\": " << info.low_bits << "}";
			first_reset = false;
		}
		for (auto &info : sync_resets_by_name(*cdc)) {
			out << (first_reset ? "\n" : ",\n") << "    {\"name\": " << json_str(info.name) << ", \"type\": \"synchronous\", \"bits\": "
			    << info.bits << ", \"active_high_bits\": " << info.high_bits << ", \"active_low_bits\": " << info.low_bits
			    << ", \"also_asynchronous_bits\": " << info.also_async_bits << "}";
			first_reset = false;
		}
		out << "\n  ],\n  \"no_reset_bits\": " << cdc->no_reset_bits() << ",\n";
	}
	out << "  \"modules\": [";
	bool first = true;
	for (auto &graph : design.modules()) {
		out << (first ? "\n" : ",\n") << "    {\"name\": " << json_str(graph->module()->name.unescape())
		    << ", \"wire_bits\": " << graph->num_bits() << ", \"nodes\": " << graph->nodes().size()
		    << ", \"unknown_direction_bits\": " << graph->num_unknown_direction_pins() << "}";
		first = false;
	}
	out << "\n  ],\n  \"findings\": [";
	first = true;
	for (const Finding *sorted : sorted_findings(findings_)) {
		const Finding &f = *sorted;
		RTLIL::Wire *w = f.wire;
		if (w == nullptr) {
			// On no signal of the design (an object of the constraints
			// that does not exist): `array` names it.
			out << (first ? "\n" : ",\n") << "    {\"rule\": " << json_str(f.rule) << ", \"severity\": \"" << severity(f.rule) << "\", \"kind\": " << json_str(f.kind)
			    << ", \"module\": " << json_str(f.module->name.unescape()) << ", \"wire\": \"\", \"object\": " << json_str(f.array)
			    << ", \"waived\": " << (f.waived ? "true" : "false") << ", \"waiver\": " << json_str(f.waiver_reason)
			    << ", \"text\": " << json_str(f.text) << "}";
			first = false;
			continue;
		}
		const char *port = w->port_input && w->port_output ? "inout" : w->port_input ? "input" : w->port_output ? "output" : "";
		out << (first ? "\n" : ",\n") << "    {\"rule\": " << json_str(f.rule) << ", \"severity\": \"" << severity(f.rule) << "\", \"kind\": " << json_str(f.kind)
		    << ", \"module\": " << json_str(f.module->name.unescape()) << ", \"wire\": " << json_str(w->name.unescape())
		    << ", \"public\": " << (w->name.isPublic() ? "true" : "false") << ", \"width\": " << w->width
		    << ", \"lo\": " << f.lo << ", \"hi\": " << f.hi << ", \"range\": " << json_str(wire_range_str(w, f.lo, f.hi))
		    << ", \"array\": " << json_str(f.array) << ", \"elements\": " << f.elements << ", \"bits\": " << f.bits
		    << ", \"port\": " << json_str(port) << ", \"src\": " << json_str(w->get_src_attribute()) << ", \"source_src\": " << json_str(f.source_src) << ", \"register_src\": " << json_str(f.register_src)
		    << ", \"attrs\": [";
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

namespace {

// `mem[12][3]` -> base `mem`, indices {12, 3}.  False for a name with no
// trailing `[number]`.
bool element_name(const std::string &name, std::string &base, std::vector<int> &indices)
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

// "[0-122], [124-1023]" for one-dimensional indices, the first few otherwise.
std::string index_list(std::vector<std::vector<int>> indices)
{
	std::sort(indices.begin(), indices.end());
	std::string text;
	bool flat = true;
	for (auto &index : indices)
		flat = flat && index.size() == 1;
	int shown = 0;
	for (size_t i = 0; i < indices.size();) {
		size_t j = i;
		while (flat && j + 1 < indices.size() && indices[j + 1][0] == indices[j][0] + 1)
			j++;
		if (++shown > 6)
			return text + ", ...";
		text += text.empty() ? "" : ", ";
		if (flat) {
			text += i == j ? stringf("[%d]", indices[i][0]) : stringf("[%d-%d]", indices[i][0], indices[j][0]);
		} else {
			for (int v : indices[i])
				text += stringf("[%d]", v);
		}
		i = j + 1;
	}
	return text;
}

} // namespace

std::vector<Finding> group_array_findings(const ModuleGraph &graph, std::vector<Finding> findings)
{
	struct Group {
		std::vector<size_t> members;
		std::vector<std::vector<int>> indices;
	};
	std::map<std::tuple<std::string, std::string, std::string>, Group> groups; // (kind, text, array)
	std::string base;
	std::vector<int> indices;
	for (size_t i = 0; i < findings.size(); i++) {
		const Finding &f = findings[i];
		if (f.lo != 0 || f.hi != f.wire->width - 1 || !element_name(f.wire->name.unescape(), base, indices))
			continue;
		Group &group = groups[std::make_tuple(f.kind, f.text, base)];
		group.members.push_back(i);
		group.indices.push_back(indices);
	}
	std::map<std::string, int> array_size;
	for (auto wire : graph.wires())
		if (element_name(wire->name.unescape(), base, indices))
			array_size[base]++;
	std::vector<bool> drop(findings.size(), false);
	for (auto &it : groups) {
		Group &group = it.second;
		if (group.members.size() < 2)
			continue;
		Finding &first = findings[group.members[0]];
		int bits = 0;
		for (size_t member : group.members) {
			bits += findings[member].bits ? findings[member].bits : findings[member].hi - findings[member].lo + 1;
			drop[member] = member != group.members[0];
		}
		first.array = std::get<2>(it.first);
		first.elements = int(group.members.size());
		first.bits = bits;
		first.text = stringf("%d of %d array elements, %s: %s", first.elements, array_size[first.array], first.text,
				     index_list(group.indices));
	}
	std::vector<Finding> result;
	for (size_t i = 0; i < findings.size(); i++)
		if (!drop[i])
			result.push_back(std::move(findings[i]));
	return result;
}

std::vector<std::unique_ptr<Check>> all_checks()
{
	std::vector<std::unique_ptr<Check>> checks;
	checks.push_back(make_connectivity_check());
	checks.push_back(make_comb_loop_check());
	checks.push_back(make_multi_driver_check());
	checks.push_back(make_latch_check());
	checks.push_back(make_xsource_check());
	checks.push_back(make_stuck_check());
	checks.push_back(make_portwidth_check());
	checks.push_back(make_tristate_check());
	checks.push_back(make_fsm_check());
	checks.push_back(make_dead_check());
	checks.push_back(make_casepragma_check());
	checks.push_back(make_testability_check());
	for (auto &check : make_design_rule_checks())
		checks.push_back(std::move(check));
	return checks;
}

} // namespace checkrtl
YOSYS_NAMESPACE_END
