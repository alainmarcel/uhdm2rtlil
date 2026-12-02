// Yosys plugin: checkrtl -- structural checks on word-level RTLIL.
//
// Meant to run right after `hierarchy` and before any synthesis step, while
// the design still has its vectors, its arithmetic operators over slices and
// its processes.  It never modifies the design.
//
// Usage:
//   yosys -m checkrtl.so -p "read_verilog -sv top.sv; hierarchy -top top; checkrtl"
//
// Layout of this directory: see README.md.

#include <fstream>

#include "check.h"

USING_YOSYS_NAMESPACE
using namespace checkrtl;

PRIVATE_NAMESPACE_BEGIN

struct CheckRtlPass : public Pass {
	CheckRtlPass() : Pass("checkrtl", "structural checks on RTLIL before synthesis") {}

	void help() override
	{
		log("\n");
		log("    checkrtl [options] [selection]\n");
		log("\n");
		log("Check the selected modules for structural problems.  Run it after\n");
		log("'hierarchy' and before 'proc' or any synthesis pass: it reads processes,\n");
		log("cells and connections as they are and does not modify the design.\n");
		log("\n");
		log("Rules:\n");
		for (auto &check : all_checks())
			for (auto &rule : check->rules())
				log("    %-10s %s\n", rule.id, rule.description);
		log("\n");
		log("    -rule <id>\n");
		log("        Run only this rule.  May be given several times.  Default: all.\n");
		log("\n");
		log("    -public\n");
		log("        Report only wires with a public name (no '$' wires).\n");
		log("\n");
		log("    -all\n");
		log("        For 'unused', also report wires a frontend generated ('$' wires,\n");
		log("        locals of inlined functions), wires named '*unused*', wires marked\n");
		log("        (* keep *), and variables that are only read inside the process\n");
		log("        that writes them.\n");
		log("\n");
		log("    -max-pins <n>\n");
		log("        Name at most <n> drivers or users per finding (default 3).\n");
		log("\n");
		log("    -assert\n");
		log("        Fail with an error if there is any finding.\n");
		log("\n");
		log("    -expect <id> <n>\n");
		log("        Fail with an error unless rule <id> has exactly <n> findings.\n");
		log("\n");
		log("    -sync-modules <file.json>\n");
		log("        For 'cdc': module names to trust as synchronizers, as a JSON list\n");
		log("        (or {\"synchronizers\": [...]}).  '*' and '?' are wildcards.  A\n");
		log("        module whose name contains '_sync' is always trusted.\n");
		log("\n");
		log("    -waivers <file.json>\n");
		log("        Findings that are known and accepted.  A JSON list (or\n");
		log("        {\"waivers\": [...]}) of objects with a 'reason' and any of 'rule',\n");
		log("        'kind', 'module', 'signal'; '*' and '?' are wildcards.  A waived\n");
		log("        finding is logged but is not a warning and is not counted.  A\n");
		log("        waiver that covers nothing is reported.  A signal can also carry\n");
		log("        (* checkrtl_waive *) or (* checkrtl_waive = \"cdc unused\" *).\n");
		log("\n");
		log("    -json <file>\n");
		log("        Also write every finding, with the attributes of its wire, to <file>.\n");
		log("\n");
		log("The number of findings of each rule is stored in the scratchpad as\n");
		log("'checkrtl.<id>'.\n");
		log("\n");
	}

	void execute(std::vector<std::string> args, RTLIL::Design *design) override
	{
		auto checks = all_checks();
		std::set<std::string> known, enabled;
		for (auto &check : checks)
			for (auto &rule : check->rules())
				known.insert(rule.id);

		CheckOptions options;
		bool assert_clean = false;
		std::map<std::string, int> expected;
		std::string json_file;
		SyncModules sync_modules;
		std::vector<Waiver> waivers;

		auto rule_arg = [&](const std::string &id) {
			if (!known.count(id))
				log_cmd_error("checkrtl: unknown rule '%s'.\n", id);
			return id;
		};

		size_t argidx;
		for (argidx = 1; argidx < args.size(); argidx++) {
			if (args[argidx] == "-rule" && argidx + 1 < args.size()) {
				enabled.insert(rule_arg(args[++argidx]));
				continue;
			}
			if (args[argidx] == "-public") {
				options.public_only = true;
				continue;
			}
			if (args[argidx] == "-all") {
				options.report_all = true;
				continue;
			}
			if (args[argidx] == "-max-pins" && argidx + 1 < args.size()) {
				options.max_pins = atoi(args[++argidx].c_str());
				continue;
			}
			if (args[argidx] == "-assert") {
				assert_clean = true;
				continue;
			}
			if (args[argidx] == "-expect" && argidx + 2 < args.size()) {
				std::string id = rule_arg(args[++argidx]);
				expected[id] = atoi(args[++argidx].c_str());
				continue;
			}
			if (args[argidx] == "-sync-modules" && argidx + 1 < args.size()) {
				std::string error = sync_modules.load_json(args[++argidx]);
				if (!error.empty())
					log_cmd_error("checkrtl: %s\n", error);
				continue;
			}
			if (args[argidx] == "-waivers" && argidx + 1 < args.size()) {
				std::string error = load_waivers(args[++argidx], waivers);
				if (!error.empty())
					log_cmd_error("checkrtl: %s\n", error);
				continue;
			}
			if (args[argidx] == "-json" && argidx + 1 < args.size()) {
				json_file = args[++argidx];
				continue;
			}
			break;
		}
		extra_args(args, argidx, design);

		if (enabled.empty())
			enabled = known;

		log_header(design, "Executing CHECKRTL pass (structural checks on RTLIL).\n");

		DesignGraph graph(design, design->selected_unboxed_modules());
		DesignLiveness liveness(graph);
		std::unique_ptr<DesignCombGraph> comb;
		if (enabled.count("combloop") || enabled.count("cdc"))
			comb = std::make_unique<DesignCombGraph>(graph);
		std::unique_ptr<DesignSeq> seq;
		std::unique_ptr<DesignCdc> cdc;
		if (enabled.count("cdc")) {
			seq = std::make_unique<DesignSeq>(graph, *comb, sync_modules);
			cdc = std::make_unique<DesignCdc>(graph, *seq);
			log("Clock domains of the design (%d instance%s):\n", int(cdc->instances().size()), cdc->instances().size() == 1 ? "" : "s");
			for (DomainId d = 0; d < cdc->num_domains(); d++)
				log("  %-30s %d register bit%s\n", cdc->domain_name(d), int(cdc->domain_register_bits(d)),
				    cdc->domain_register_bits(d) == 1 ? "" : "s");
			if (cdc->num_domains() == 0)
				log("  none: the design has no register with an identified clock.\n");
			if (cdc->unknown_clock_bits() > 0)
				log("  %d register bits have a clock that could not be identified and are left out of 'cdc'.\n",
				    int(cdc->unknown_clock_bits()));
		}
		CheckContext context{graph, liveness, comb.get(), cdc.get(), enabled, options};
		Reporter reporter;
		reporter.set_waivers(waivers);

		for (auto &module_graph : graph.modules()) {
			log("Checking module %s (%d wire bits, %d graph nodes)...\n", module_graph->module()->name.unescape(),
			    int(module_graph->num_bits()), int(module_graph->nodes().size()));
			if (module_graph->num_unknown_direction_pins() > 0)
				log("  %d cell port bits have no known direction and are treated as both driver and user.\n",
				    int(module_graph->num_unknown_direction_pins()));
			for (auto &check : checks)
				check->run(context, *module_graph, reporter);
		}

		for (auto &id : enabled) {
			std::string waived = reporter.waived(id) ? stringf(" (%d more waived)", reporter.waived(id)) : std::string();
			log("checkrtl: %d %s finding%s%s.\n", reporter.count(id), id, reporter.count(id) == 1 ? "" : "s", waived);
			design->scratchpad_set_int("checkrtl." + id, reporter.count(id));
			design->scratchpad_set_int("checkrtl." + id + ".waived", reporter.waived(id));
		}
		// A waiver that covers nothing is stale, or misspelt.
		for (auto &w : reporter.waivers())
			if (w.used == 0 && (w.rule.find_first_of("*?") != std::string::npos || enabled.count(w.rule)))
				log_warning("checkrtl: waiver {rule: %s, kind: %s, module: %s, signal: %s} covers no finding.\n", w.rule, w.kind,
					    w.module, w.signal);

		if (!json_file.empty()) {
			std::ofstream out(json_file);
			if (!out)
				log_cmd_error("checkrtl: cannot write '%s'.\n", json_file);
			reporter.write_json(out, graph);
		}

		for (auto &it : expected)
			if (reporter.count(it.first) != it.second)
				log_error("checkrtl: expected %d %s finding(s), found %d.\n", it.second, it.first, reporter.count(it.first));
		if (assert_clean && reporter.total() > 0)
			log_error("checkrtl: found %d problem(s).\n", reporter.total());
	}
} CheckRtlPass;

PRIVATE_NAMESPACE_END
