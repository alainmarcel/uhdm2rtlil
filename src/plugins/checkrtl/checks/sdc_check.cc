// checkrtl rule `sdc`: the design against its constraint file.
//
// The constraint file given with `-sdc` is the source of truth: it says what
// the clocks of the design are, which of them are asynchronous to each
// other, and which signals are held constant.  The design is checked against
// it, and what does not match is an error of rule `sdc`:
//
//   no_object            a clock, a generated-clock source or a case-analysis
//                        signal of the file is not in the design.
//   unconstrained        a clock root of the design that no clock of the file
//                        is on: its flip-flops are not timed.
//   not_a_clock          a clock of the file is on a signal that clocks no
//                        flip-flop.
//   not_generated        a `create_generated_clock` whose target does not
//                        come from its `-source` in the design.
//   undeclared_crossing  signals go from one clock of the file to another,
//                        and no `set_clock_groups` declares the two
//                        asynchronous: the paths are timed as synchronous.
//                        One error per pair of clocks.  (`cdc` does not
//                        report those crossings: for the constraints, there
//                        is nothing to synchronize.)
//   clock_mux            two clocks of the file are combined in logic and
//                        clock flip-flops, with no generated clock on the
//                        output and no set_clock_groups between them.
//   same_clock           two clocks the file declares asynchronous are one
//                        clock in the design.
//   unknown_clock        `set_clock_groups` names a clock the file does not
//                        define.
//
// The clocks of the report take the names the constraints give them.
//
// A clock object is found by name: `[get_ports clk]` is the top-level port
// `clk`, `[get_pins u_pll/clk_o]` the signal `clk_o` of instance `u_pll`.

#include <algorithm>
#include <functional>
#include "../clock_elab.h"
#include "../constants.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

using Elab = DesignCdc::Elab;

// Two clocks are asynchronous (or exclusive) when a `set_clock_groups` puts
// them in different groups, or lists one of them in its only group.
bool sdc_asynchronous(const checkrtl_sdc::Sdc &sdc, const std::string &a, const std::string &b)
{
	for (auto &command : sdc.groups) {
		int ga = -1, gb = -1;
		for (size_t g = 0; g < command.groups.size(); g++)
			for (auto &name : command.groups[g]) {
				if (name == a)
					ga = int(g);
				if (name == b)
					gb = int(g);
			}
		if (ga >= 0 && gb >= 0 && ga != gb)
			return true;
		if (command.groups.size() == 1 && (ga >= 0) != (gb >= 0))
			return true;
	}
	return false;
}

// The constraints cut every path from clock `from` to clock `to`
// (set_false_path, or set_max_delay -datapath_only, between clocks).
bool sdc_clock_cut(const checkrtl_sdc::Sdc &sdc, const std::string &from, const std::string &to)
{
	auto in = [](const std::vector<std::string> &names, const std::string &name) {
		return names.empty() || std::find(names.begin(), names.end(), name) != names.end();
	};
	for (auto &cut : sdc.clock_cuts)
		if (in(cut.from, from) && in(cut.to, to))
			return true;
	return false;
}

namespace {

struct Bound {
	const ModuleGraph *graph = nullptr;
	uint32_t ci = 0;
	std::vector<BitId> bits;
	std::string why;
};

// An object of the file, in the design.
Bound bind(Elab &e, const std::string &name)
{
	Bound b;
	std::string path;
	b.graph = find_design_object(*e.dc.sdc_design, name, b.bits, path, b.why);
	if (b.graph == nullptr)
		return b;
	for (uint32_t i = 0; i < e.ctx.size(); i++)
		if (e.dc.instances_[i].path == path && &e.dc.instances_[i].seq->graph() == b.graph) {
			b.ci = i;
			return b;
		}
	b.graph = nullptr;
	b.why = "its instance is not part of the elaborated design";
	return b;
}

} // namespace

// Finds the clocks of the file in the design, names the clock domains after
// them, and reports what does not match.
void sdc_bind(Elab &e)
{
	const checkrtl_sdc::Sdc *sdc = e.dc.sdc;
	if (sdc == nullptr || e.dc.sdc_design == nullptr)
		return;
	auto error = [&](const std::string &kind, const std::string &object, const std::string &text) {
		if (e.wants("sdc"))
			e.dc.sdc_errors.push_back({kind, object, text});
	};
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
	// The clock roots a signal carries.
	auto roots_of = [&](const Bound &b) {
		std::set<uint32_t> roots;
		for (BitId bit : b.bits) {
			for (uint32_t root : e.gtrace(b.ci, CombNode(b.graph->net(bit)), ModuleSeq::Trace::Clock).roots)
				if (root_bits.count(root))
					roots.insert(root);
			auto named = root_by_name.find(e.qualified(b.ci, Elab::bit_name(b.graph->sigbit(bit))));
			if (named != root_by_name.end())
				roots.insert(named->second);
		}
		return roots;
	};

	// What goes into a clock generator (a PLL): the clock on it is used,
	// although it clocks no flip-flop itself.
	std::set<uint32_t> generator_roots;
	for (uint32_t ci = 0; ci < e.ctx.size(); ci++)
		for (auto &it : e.dc.instances_[ci].seq->generator_outputs())
			for (CombNode input : it.second)
				for (uint32_t root : e.gtrace(ci, input, ModuleSeq::Trace::Clock).roots)
					generator_roots.insert(root);
	std::map<uint32_t, int> feeder_clock; // such a root -> clock of the file

	std::map<uint32_t, int> root_clock; // root -> clock of the file (a master clock wins)
	std::set<std::set<uint32_t>> generated_on; // the roots under each generated clock of the file
	for (size_t c = 0; c < sdc->clocks.size(); c++) {
		const checkrtl_sdc::Clock &clock = sdc->clocks[c];
		std::string where = stringf("%s:%d", sdc->file, clock.line);
		std::set<uint32_t> source_roots;
		if (clock.generated) {
			if (clock.source.name.empty()) {
				error("no_object", clock.name, stringf("generated clock %s (%s) has no -source", clock.name, where));
			} else {
				Bound source = bind(e, clock.source.name);
				if (source.graph == nullptr)
					error("no_object", clock.source.name,
					      stringf("the source `%s` of generated clock %s (%s) is not in the design: %s", clock.source.name,
						      clock.name, where, source.why));
				else
					source_roots = roots_of(source);
			}
		}
		for (auto &object : clock.objects) {
			Bound target = bind(e, object.name);
			if (target.graph == nullptr) {
				error("no_object", object.name,
				      stringf("clock %s (%s) is on `%s`, which is not in the design: %s", clock.name, where, object.name, target.why));
				continue;
			}
			std::set<uint32_t> roots = roots_of(target);
			if (clock.generated)
				generated_on.insert(roots);
			if (roots.empty()) {
				bool feeds = false;
				for (BitId bit : target.bits)
					for (uint32_t root : e.gtrace(target.ci, CombNode(target.graph->net(bit)), ModuleSeq::Trace::Clock).roots)
						if (generator_roots.count(root)) {
							feeds = true;
							auto slot = feeder_clock.find(root);
							if (slot == feeder_clock.end() || (sdc->clocks[slot->second].generated && !clock.generated))
								feeder_clock[root] = int(c);
						}
				if (feeds)
					continue;
				if (!target.bits.empty())
					e.add_finding("sdc", "not_a_clock", target.ci, target.bits[0],
						      stringf("clock %s of the constraints (%s) is on this signal, which clocks no flip-flop of the design",
							      clock.name, where),
						      {"clock " + clock.name});
				continue;
			}
			if (clock.generated && !source_roots.empty()) {
				bool derived = false;
				for (uint32_t root : roots)
					derived = derived || source_roots.count(root);
				if (!derived && !target.bits.empty())
					e.add_finding("sdc", "not_generated", target.ci, target.bits[0],
						      stringf("generated clock %s of the constraints (%s) is declared with source `%s`, but in the design "
							      "this signal comes from %s",
							      clock.name, where, clock.source.name, e.dc.root_names_[*roots.begin()]),
						      {"clock " + clock.name});
			}
			for (uint32_t root : roots) {
				auto slot = root_clock.find(root);
				if (slot == root_clock.end() || (sdc->clocks[slot->second].generated && !clock.generated))
					root_clock[root] = int(c);
			}
		}
	}
	// A clock output of a clock generator whose input has a clock of the
	// file: a clock the timing tool derives by itself, which no constraint
	// file declares.  It is a clock of the constraints, under its own name.
	std::vector<std::pair<uint32_t, int>> derived; // (root, the clock at the input)
	for (auto &it : root_bits) {
		if (root_clock.count(it.first))
			continue;
		auto site = e.dc.root_sites_[it.first];
		const ModuleSeq *seq = e.dc.instances_[site.first].seq;
		const std::vector<CombNode> *inputs = seq->generator_inputs(CombNode(seq->graph().net(site.second)));
		if (inputs == nullptr)
			continue;
		int from = -1;
		for (CombNode input : *inputs)
			for (uint32_t root : e.gtrace(site.first, input, ModuleSeq::Trace::Clock).roots) {
				auto declared = root_clock.find(root);
				if (declared == root_clock.end()) {
					declared = feeder_clock.find(root);
					if (declared == feeder_clock.end())
						continue;
				}
				if (from < 0)
					from = declared->second;
			}
		if (from >= 0)
			derived.push_back({it.first, from});
	}
	for (auto &it : derived) {
		checkrtl_sdc::Clock clock;
		clock.name = e.dc.root_names_[it.first];
		clock.generated = true;
		clock.source.name = sdc->clocks[it.second].name;
		clock.derived_from = sdc->clocks[it.second].derived_from >= 0 ? sdc->clocks[it.second].derived_from : it.second;
		root_clock[it.first] = int(sdc->clocks.size());
		e.dc.sdc->clocks.push_back(clock);
	}
	// `get_clocks -of_objects x`: the clocks the file defines on `x`, or
	// the clock of the design signal behind it (a derived clock has no
	// definition to look at).
	auto clocks_of = [&](std::vector<std::string> &names, int line) {
		std::vector<std::string> resolved;
		for (auto &name : names) {
			if (name.empty() || name[0] != checkrtl_sdc::kClocksOf) {
				resolved.push_back(name);
				continue;
			}
			const std::string object = name.substr(1);
			std::vector<std::string> found;
			for (auto &clock : sdc->clocks)
				for (auto &on : clock.objects)
					if (on.name == object)
						found.push_back(clock.name);
			if (found.empty()) {
				Bound b = bind(e, object);
				if (b.graph == nullptr) {
					error("no_object", object,
					      stringf("`get_clocks -of_objects %s` (%s:%d): `%s` is not in the design: %s", object, sdc->file, line,
						      object, b.why));
					continue;
				}
				for (uint32_t root : roots_of(b)) {
					auto clock = root_clock.find(root);
					if (clock != root_clock.end())
						found.push_back(sdc->clocks[clock->second].name);
				}
			}
			if (found.empty())
				error("unknown_clock", object,
				      stringf("`get_clocks -of_objects %s` (%s:%d): the constraints have no clock on `%s`", object, sdc->file, line,
					      object));
			for (auto &clock : found)
				if (std::find(resolved.begin(), resolved.end(), clock) == resolved.end())
					resolved.push_back(clock);
		}
		names = resolved;
	};
	for (auto &command : e.dc.sdc->groups)
		for (auto &group : command.groups)
			clocks_of(group, command.line);
	for (auto &cut : e.dc.sdc->clock_cuts) {
		bool had_from = !cut.from.empty(), had_to = !cut.to.empty();
		clocks_of(cut.from, cut.line);
		clocks_of(cut.to, cut.line);
		// An end that names no clock cuts nothing (an empty side would be
		// every clock).
		if ((had_from && cut.from.empty()) || (had_to && cut.to.empty()))
			cut.from = cut.to = {std::string(1, checkrtl_sdc::kClocksOf)};
	}

	// A signal that reaches clock pins only together with a clock of the
	// file is the select of a clock multiplexer or the enable of a clock
	// gate, not a clock the file forgot.  And two clocks of the file that
	// reach the same clock pins meet in logic: the constraints have to say
	// what the clock behind is (create_generated_clock on the output) and
	// that the two are never active together (set_clock_groups).
	std::set<uint32_t> alone, with_declared;
	std::set<std::pair<int, int>> muxed;
	for (DomainId d = 0; d < e.dc.num_domains(); d++) {
		const DesignCdc::DomainInfo &info = e.dc.domain(d);
		std::vector<int> declared;
		for (uint32_t root : info.roots) {
			auto clock = root_clock.find(root);
			if (clock != root_clock.end() && std::find(declared.begin(), declared.end(), clock->second) == declared.end())
				declared.push_back(clock->second);
		}
		for (uint32_t root : info.roots)
			(declared.empty() ? alone : with_declared).insert(root);
		if (declared.size() < 2 || info.bits + info.memories == 0)
			continue;
		if (generated_on.count(std::set<uint32_t>(info.roots.begin(), info.roots.end())))
			continue;
		for (size_t a = 0; a < declared.size(); a++)
			for (size_t b = a + 1; b < declared.size(); b++) {
				const checkrtl_sdc::Clock &ca = sdc->clocks[declared[a]], &cb = sdc->clocks[declared[b]];
				// One of them generated from the other is one clock twice.
				if ((ca.generated && !cb.generated) || (cb.generated && !ca.generated))
					continue;
				if (sdc_asynchronous(*sdc, ca.name, cb.name) || !muxed.insert({std::min(declared[a], declared[b]), std::max(declared[a], declared[b])}).second)
					continue;
				// On the select or the enable, when there is one.
				uint32_t at = info.roots[0];
				for (uint32_t root : info.roots)
					if (!root_clock.count(root)) {
						at = root;
						break;
					}
				auto site = e.dc.root_sites_[at];
				e.add_finding("sdc", "clock_mux", site.first, site.second,
					      stringf("clocks %s and %s of the constraints are combined in logic (a clock multiplexer) and clock %d "
						      "flip-flop bit%s (domain %s); the constraints have no create_generated_clock on the output and "
						      "no set_clock_groups that declares the two exclusive",
						      ca.name, cb.name, int(info.bits), info.bits == 1 ? "" : "s", e.dc.domain_name(d)),
					      {"clock " + ca.name, "clock " + cb.name});
			}
	}
	for (auto &it : root_bits) {
		if (root_clock.count(it.first) || it.second == 0)
			continue;
		if (with_declared.count(it.first) && !alone.count(it.first))
			continue;
		auto site = e.dc.root_sites_[it.first];
		e.add_finding("sdc", "unconstrained", site.first, site.second,
			      stringf("clock %s of the design (%d flip-flop bit%s and memory ports) is not a clock of %s", e.dc.root_names_[it.first],
				      int(it.second), it.second == 1 ? "" : "s", sdc->file),
			      {"clock " + e.dc.root_names_[it.first]});
	}
	// set_clock_groups: every name is a clock of the file.
	std::set<std::string> names;
	for (auto &clock : sdc->clocks)
		names.insert(clock.name);
	for (auto &command : sdc->groups)
		for (auto &group : command.groups)
			for (auto &name : group)
				if (!names.count(name))
					error("unknown_clock", name,
					      stringf("set_clock_groups (%s:%d) names clock `%s`, which the constraints do not define", sdc->file,
						      command.line, name));

	for (auto &cut : sdc->clock_cuts)
		for (auto *side : {&cut.from, &cut.to})
			for (auto &name : *side)
				if (!names.count(name))
					error("unknown_clock", name,
					      stringf("a path cut between clocks (%s:%d) names clock `%s`, which the constraints do not define",
						      sdc->file, cut.line, name));

	// A domain is a clock of the file when it has one root and a clock is
	// on it.  (A clock mux keeps its set of roots.)
	e.sdc_domain_clock.assign(e.dc.num_domains(), -1);
	e.dc.sdc_domain_names.assign(e.dc.num_domains(), "");
	for (DomainId d = 0; d < e.dc.num_domains(); d++) {
		const std::vector<uint32_t> &roots = e.dc.domain(d).roots;
		if (roots.size() != 1)
			continue;
		auto clock = root_clock.find(roots[0]);
		if (clock == root_clock.end())
			continue;
		e.sdc_domain_clock[d] = clock->second;
		e.dc.sdc_domain_names[d] = sdc->clocks[clock->second].name;
	}
	e.sdc_bound = !root_clock.empty();

	// The registers the file cuts the paths to.  A register is named as a
	// place and route tool names it (`u_a/sync_reg[0]`, the cell, or
	// `u_a/sync_reg[0]/D`, its data pin), with or without the `_reg` a
	// synthesis tool adds to the name of the signal, and `*` for any text.
	if (!sdc->cuts.empty()) {
		std::function<bool(const char *, const char *)> glob = [&](const char *pattern, const char *text) {
			for (; *pattern != 0; pattern++, text++) {
				if (*pattern == '*') {
					for (const char *rest = text;; rest++) {
						if (glob(pattern + 1, rest))
							return true;
						if (*rest == 0)
							return false;
					}
				}
				if (*text == 0 || *pattern != *text)
					return false;
			}
			return *text == 0;
		};
		auto slashes = [](std::string name) {
			for (auto &c : name)
				if (c == '.')
					c = '/';
			return name;
		};
		struct Pattern {
			std::string whole, cell; // as written, and without a last `/PIN`
			size_t cut = 0, object = 0;
			bool found = false;
		};
		std::vector<Pattern> patterns;
		for (size_t c = 0; c < sdc->cuts.size(); c++)
			for (size_t o = 0; o < sdc->cuts[c].to.size(); o++) {
				Pattern pattern;
				pattern.whole = slashes(sdc->cuts[c].to[o].name);
				size_t pin = pattern.whole.rfind('/');
				pattern.cell = pin == std::string::npos ? "" : pattern.whole.substr(0, pin);
				pattern.cut = c;
				pattern.object = o;
				patterns.push_back(pattern);
			}
		for (uint32_t ci = 0; ci < e.ctx.size(); ci++) {
			const ModuleSeq *seq = e.dc.instances_[ci].seq;
			const ModuleGraph &g = seq->graph();
			std::string path = slashes(e.dc.instances_[ci].path);
			for (auto &reg : seq->regs())
				for (BitId bit : g.net_bits(g.net(reg.q))) {
					RTLIL::SigBit sigbit = g.sigbit(bit);
					if (sigbit.wire == nullptr || !sigbit.wire->name.isPublic())
						continue;
					std::string wire = (path.empty() ? "" : path + "/") + slashes(g.module()->twines().unescaped_str(sigbit.wire->name));
					std::string index = sigbit.wire->width == 1 ? "" : stringf("[%d]", sigbit.wire->start_offset + sigbit.offset);
					std::string names[2] = {wire + index, wire + "_reg" + index};
					for (auto &pattern : patterns)
						for (auto &name : names)
							if (glob(pattern.whole.c_str(), name.c_str()) || (!pattern.cell.empty() && glob(pattern.cell.c_str(), name.c_str()))) {
								pattern.found = true;
								e.sdc_cut.insert({ci, uint32_t(g.net(reg.q))});
							}
				}
		}
		for (auto &pattern : patterns)
			if (!pattern.found) {
				const std::string &name = sdc->cuts[pattern.cut].to[pattern.object].name;
				error("no_object", name,
				      stringf("the end `%s` of a path the constraints cut (%s:%d) is not a register of the design", name, sdc->file,
					      sdc->cuts[pattern.cut].line));
			}
	}

	// Two clocks declared asynchronous that are one clock in the design.
	std::map<int, std::vector<uint32_t>> clock_roots;
	for (auto &it : root_clock)
		clock_roots[it.second].push_back(it.first);
	for (size_t a = 0; a < sdc->clocks.size(); a++)
		for (size_t b = a + 1; b < sdc->clocks.size(); b++) {
			if (!sdc_asynchronous(*sdc, sdc->clocks[a].name, sdc->clocks[b].name))
				continue;
			// (root_clock keeps one clock per root: compare the objects)
			// A generated clock is the clock that comes from its -source:
			// on the output of a clock multiplexer, where each input has
			// its own generated clock (-add), each of them is one input
			// of the multiplexer and not the other.
			// With -master_clock it is that clock alone, of those on its
			// source: a clock forwarded from one of the generated clocks of
			// a multiplexer is not the other input.
			std::function<std::set<uint32_t>(const checkrtl_sdc::Clock &, int)> design_roots = [&](const checkrtl_sdc::Clock &clock,
													       int depth) -> std::set<uint32_t> {
				std::set<uint32_t> roots;
				for (auto &object : clock.objects) {
					Bound t = bind(e, object.name);
					if (t.graph != nullptr)
						for (uint32_t r : roots_of(t))
							roots.insert(r);
				}
				if (!clock.generated)
					return roots;
				if (!clock.source.name.empty()) {
					Bound from = bind(e, clock.source.name);
					std::set<uint32_t> through;
					if (from.graph != nullptr)
						for (uint32_t r : roots_of(from))
							if (roots.count(r))
								through.insert(r);
					if (!through.empty())
						roots = through;
				}
				if (!clock.master.empty() && depth < 16)
					for (auto &master : sdc->clocks)
						if (master.name == clock.master && &master != &clock) {
							std::set<uint32_t> through;
							for (uint32_t r : design_roots(master, depth + 1))
								if (roots.count(r))
									through.insert(r);
							if (!through.empty())
								roots = through;
							break;
						}
				return roots;
			};
			std::set<uint32_t> ra = design_roots(sdc->clocks[a], 0), rb = design_roots(sdc->clocks[b], 0);
			for (uint32_t r : ra)
				if (rb.count(r)) {
					auto site = e.dc.root_sites_[r];
					e.add_finding("sdc", "same_clock", site.first, site.second,
						      stringf("clocks %s and %s are declared asynchronous by the constraints, but both are this clock "
							      "in the design",
							      sdc->clocks[a].name, sdc->clocks[b].name),
						      {"clock " + sdc->clocks[a].name, "clock " + sdc->clocks[b].name});
					break;
				}
		}
}

// After the crossings are known: the pairs of clocks that exchange signals
// and that the constraints time as synchronous.
void sdc_finish(Elab &e)
{
	const checkrtl_sdc::Sdc *sdc = e.dc.sdc;
	if (sdc == nullptr)
		return;
	for (auto &it : e.sdc_pairs) {
		const std::string &from = sdc->clocks[it.first.first].name, &to = sdc->clocks[it.first.second].name;
		const Elab::SdcPair &pair = it.second;
		e.add_finding("sdc", "undeclared_crossing", pair.ci, pair.bit,
			      stringf("%d signal%s of clock %s %s captured in clock %s (%d with no synchronizer), and the constraints do not "
				      "declare the two clocks asynchronous (set_clock_groups): these paths are timed as synchronous; this is the "
				      "first of them",
				      int(pair.crossings), pair.crossings == 1 ? "" : "s", from, pair.crossings == 1 ? "is" : "are", to,
				      int(pair.unsynchronized)),
			      {"from clock " + from, "to clock " + to});
	}
}

} // namespace checkrtl
YOSYS_NAMESPACE_END
