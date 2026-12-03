// checkrtl rule `casepragma`: a case statement that promises something it
// does not keep.  After Cummings, "full_case parallel_case, the Evil Twins of
// Verilog Synthesis" (SNUG 1999) and its SystemVerilog sequel on `unique` and
// `priority` (SNUG 2005).
//
// `full_case` (and `priority case` / `unique case` with no default) tells
// synthesis that the items listed are all the values there are; the values
// not listed become don't-cares.  A simulator knows nothing of that: it keeps
// the old value, or takes the default assignment written before the case.
// `parallel_case` (and `unique case`) tells synthesis that no two items can
// match at once, and the priority among them is dropped; a simulator takes
// the first that matches.  Either way the gates and the simulation differ.
//
//   not_full   the case is declared full, has no default, and its items do
//              not cover every value of what it tests.  With -all only:
//              `unique case` on an opcode or a state with no default is how
//              much SystemVerilog is written, and means it.
//   overlap    the case is declared parallel, and two of its items match a
//              common value.
//
// A case declared full that IS full, and one declared parallel whose items
// are disjoint, promise nothing false and are not reported.

#include <set>

#include "../check.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

namespace {

struct CasePragmaCheck : Check {
	std::vector<Rule> rules() const override
	{
		return {{"casepragma", "a case declared full or parallel (full_case, parallel_case, unique, priority) that is not"}};
	}

	static RTLIL::Wire *assigned_wire(const RTLIL::CaseRule &rule)
	{
		for (auto &action : rule.actions)
			for (auto &chunk : action.first.chunks())
				if (chunk.wire != nullptr)
					return chunk.wire;
		for (auto sw : rule.switches)
			for (auto cs : sw->cases)
				if (RTLIL::Wire *wire = assigned_wire(*cs))
					return wire;
		return nullptr;
	}

	// `$0\y[3:0]` -> `y`.
	static RTLIL::Wire *user_wire(RTLIL::Module *module, RTLIL::Wire *wire)
	{
		if (wire == nullptr || wire->name.isPublic())
			return wire;
		std::string name = wire->name.unescape();
		size_t start = name.find('\\');
		if (start == std::string::npos)
			return wire;
		std::string base = name.substr(start + 1);
		size_t bracket = base.rfind('[');
		if (bracket != std::string::npos && base.back() == ']')
			base = base.substr(0, bracket);
		RTLIL::Wire *found = module->wire(RTLIL::escape_id(base));
		return found != nullptr ? found : wire;
	}

	// A pattern, bit by bit: '0', '1', or '-' for a bit that is not tested.
	static bool pattern_of(const RTLIL::SigSpec &value, std::string &pattern)
	{
		if (!value.is_fully_const())
			return false;
		pattern.clear();
		for (auto bit : value.as_const())
			pattern += bit == RTLIL::State::S0 ? '0' : bit == RTLIL::State::S1 ? '1' : '-';
		return true;
	}
	static bool overlap(const std::string &a, const std::string &b)
	{
		if (a.size() != b.size())
			return false;
		for (size_t i = 0; i < a.size(); i++)
			if (a[i] != '-' && b[i] != '-' && a[i] != b[i])
				return false;
		return true;
	}
	static bool matches(const std::string &pattern, uint32_t value)
	{
		for (size_t i = 0; i < pattern.size(); i++)
			if (pattern[i] != '-' && (pattern[i] == '1') != ((value >> i) & 1))
				return false;
		return true;
	}
	static std::string shown(const std::string &pattern)
	{
		std::string text(pattern.rbegin(), pattern.rend());
		for (auto &c : text)
			if (c == '-')
				c = '?';
		return stringf("%d'b%s", int(pattern.size()), text);
	}

	void walk(bool all, RTLIL::Module *module, const RTLIL::CaseRule &rule, Reporter &reporter) const
	{
		for (auto sw : rule.switches) {
			bool full = sw->get_bool_attribute(ID::full_case), parallel = sw->get_bool_attribute(ID::parallel_case);
			if (full || parallel) {
				std::vector<std::string> patterns;
				bool has_default = false, known = true;
				for (auto cs : sw->cases) {
					if (cs->compare.empty()) {
						// The frontends give a case declared full a last arm
						// that assigns `x`: the don't-care itself, not a
						// default the designer wrote.
						bool only_x = !cs->actions.empty() && cs->switches.empty();
						for (auto &action : cs->actions)
							for (auto bit : action.second)
								if (bit.wire != nullptr || bit.data != RTLIL::State::Sx)
									only_x = false;
						if (!only_x)
							has_default = true;
					}
					for (auto &value : cs->compare) {
						std::string pattern;
						if (pattern_of(value, pattern))
							patterns.push_back(pattern);
						else
							known = false; // an item that is not a constant
					}
				}
				RTLIL::Wire *wire = user_wire(module, assigned_wire(rule));
				for (auto cs : sw->cases)
					if (wire == nullptr)
						wire = user_wire(module, assigned_wire(*cs));
				auto report = [&](const char *kind, const std::string &text) {
					if (wire == nullptr || !wire->name.isPublic())
						return;
					Finding f{"casepragma", kind, module, wire, 0, wire->width - 1, text, {}, "", 1, wire->width};
					std::string src = sw->get_src_attribute();
					if (!src.empty())
						f.pins.push_back("case at " + src);
					reporter.report(std::move(f));
				};
				int width = sw->signal.size();
				if (all && full && !has_default && known && width <= 16) {
					// The first value no item matches.
					uint32_t missing = 0, count = 0;
					for (uint32_t v = 0; v < (1u << width); v++) {
						bool hit = false;
						for (auto &pattern : patterns)
							if (matches(pattern, v)) {
								hit = true;
								break;
							}
						if (!hit && count++ == 0)
							missing = v;
					}
					if (count > 0) {
						std::string value;
						for (int i = width - 1; i >= 0; i--)
							value += ((missing >> i) & 1) ? '1' : '0';
						report("not_full", stringf("the case on %s is declared full (full_case, priority or unique) and has no default, "
									   "but %d of its %d values match no item (%d'b%s is the first): synthesis makes them "
									   "don't-cares, simulation does not",
									   sig_str(sw->signal), int(count), 1 << width, width, value));
					}
				}
				if (parallel) {
					bool found = false;
					size_t item_a = 0, item_b = 0;
					// Items of different arms only: `2'b0?, 2'b00: ...` is one arm.
					std::vector<std::pair<size_t, std::string>> by_arm;
					size_t arm = 0;
					for (auto cs : sw->cases) {
						for (auto &value : cs->compare) {
							std::string pattern;
							if (pattern_of(value, pattern))
								by_arm.push_back({arm, pattern});
						}
						arm++;
					}
					for (size_t i = 0; i < by_arm.size() && !found; i++)
						for (size_t j = i + 1; j < by_arm.size() && !found; j++)
							if (by_arm[i].first != by_arm[j].first && overlap(by_arm[i].second, by_arm[j].second)) {
								found = true;
								item_a = i;
								item_b = j;
							}
					if (found)
						report("overlap", stringf("the case on %s is declared parallel (parallel_case or unique), but its items %s and %s "
									  "can match the same value: synthesis drops the priority between them, simulation "
									  "takes the first",
									  sig_str(sw->signal), shown(by_arm[item_a].second), shown(by_arm[item_b].second)));
				}
			}
			for (auto cs : sw->cases)
				walk(all, module, *cs, reporter);
		}
	}

	void run(const CheckContext &context, const ModuleGraph &graph, Reporter &reporter) const override
	{
		if (!context.enabled.count("casepragma"))
			return;
		RTLIL::Module *module = graph.module();
		for (auto &it : module->processes)
			walk(context.options.report_all, module, it.second->root_case, reporter);
	}
};

} // namespace

std::unique_ptr<Check> make_casepragma_check() { return std::make_unique<CasePragmaCheck>(); }

} // namespace checkrtl
YOSYS_NAMESPACE_END
