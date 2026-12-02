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
		log("\n");		log("It works in four phases: build the design-level graph; find the\n");
		log("combinational loops and mark them on the graph; trace every clock and\n");
		log("asynchronous reset to its root and report the domains; run the checks.\n");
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
		log("        that writes them.  For 'rdc', also report a crossing into a flop\n");
		log("        with no asynchronous reset when the design has a single reset.\n");
		log("\n");
		log("    -max-depth <n>\n");
		log("        For 'depth': report combinational paths of more than <n> levels of\n");
		log("        logic (default 40).\n");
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
		log("    -power <file.json>\n");
		log("        For 'power': the power domains, as sets of instances, and the\n");
		log("        modules that are isolation cells: {\"domains\": [{\"name\": \"PD_CORE\",\n");
		log("        \"instances\": [\"u_core\"]}], \"isolation\": [\"*_iso\"]}.\n");
		log("\n");
		log("    -connections <file.json>\n");
		log("        For 'connspec': connections the design must or must not have,\n");
		log("        {\"connections\": [{\"from\": \"u_a.irq\", \"to\": \"u_b.irq_in[3]\",\n");
		log("        \"expect\": \"direct\"}, ...]}.  'expect' is direct (the same wire),\n");
		log("        comb (a combinational path), any (a path, registers included) or\n");
		log("        none (no path).\n");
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
		std::vector<ConnSpec> conn_specs;
		PowerSpec power;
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
			if (args[argidx] == "-max-depth" && argidx + 1 < args.size()) {
				options.max_depth = atoi(args[++argidx].c_str());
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
			if (args[argidx] == "-power" && argidx + 1 < args.size()) {
				std::string error = load_power_spec(args[++argidx], power);
				if (!error.empty())
					log_cmd_error("checkrtl -power: %s.\n", error);
				continue;
			}
			if (args[argidx] == "-connections" && argidx + 1 < args.size()) {
				std::string error = load_conn_specs(args[++argidx], conn_specs);
				if (!error.empty())
					log_cmd_error("checkrtl -connections: %s.\n", error);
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
		Reporter reporter;
		reporter.set_waivers(waivers);

		// ---- Phase 1: the design-level graph --------------------------
		// Connectivity of every module, what is observable from the top of
		// the design, and the combinational dependencies, where a child
		// instance stands as its own input-to-output dependencies.
		log("\nPhase 1: building the design graph.\n");
		DesignGraph graph(design, design->selected_unboxed_modules());
		DesignLiveness liveness(graph);
		DesignCombGraph comb(graph);
		size_t wire_bits = 0, nodes = 0, comb_arcs = 0, unknown_pins = 0, tops = 0;
		for (auto &module_graph : graph.modules()) {
			wire_bits += module_graph->num_bits();
			nodes += module_graph->nodes().size();
			unknown_pins += module_graph->num_unknown_direction_pins();
			tops += graph.instances_of(module_graph->module()).empty();
			if (const CombGraph *cg = comb.of(module_graph.get()))
				comb_arcs += cg->num_arcs();
		}
		log("  %d module%s (%d top), %d wire bits, %d cells, processes and ports, %d combinational arcs.\n",
		    int(graph.modules().size()), graph.modules().size() == 1 ? "" : "s", int(tops), int(wire_bits), int(nodes), int(comb_arcs));
		if (unknown_pins > 0)
			log("  %d cell port bits have no known direction and are treated as both driver and user.\n", int(unknown_pins));

		// ---- Phase 2: combinational loops -----------------------------
		// Found first, and annotated on the graph: the tracing that follows
		// walks the same graph and must know which nodes sit on a loop.
		log("\nPhase 2: combinational loop analysis.\n");
		DesignLoops loops(graph, comb);
		CheckContext context{graph, liveness, &comb, &loops, nullptr, enabled, options};
		for (auto &module_graph : graph.modules())
			for (auto &check : checks)
				if (check->phase() == 2)
					check->run(context, *module_graph, reporter);
		log("  %d combinational loop%s in %d module%s%s.\n", int(loops.num_loops()), loops.num_loops() == 1 ? "" : "s",
		    int(loops.num_modules_with_loops()), loops.num_modules_with_loops() == 1 ? "" : "s",
		    loops.num_loops() ? "; the nodes on them are marked on the graph" : "");

		// ---- Phase 3: clock and reset tracing --------------------------
		// The design is elaborated, and every clock and asynchronous reset
		// is traced to the root it comes from.
		log("\nPhase 3: clock and reset tracing.\n");
		DesignSeq seq(graph, comb, sync_modules);
		DesignCdc cdc(graph, seq);
		log("  %d instance%s, %d flip-flop bits, %d clock domain%s.\n", int(cdc.instances().size()),
		    cdc.instances().size() == 1 ? "" : "s", int(cdc.register_bits()), int(cdc.num_domains()), cdc.num_domains() == 1 ? "" : "s");
		for (DomainId d = 0; d < cdc.num_domains(); d++) {
			const DesignCdc::DomainInfo &info = cdc.domain(d);
			std::string detail = stringf("%d on the clock itself", int(info.bits - info.divided_bits - info.gated_bits));
			if (info.gated_bits)
				detail += stringf(", %d on a gated clock", int(info.gated_bits));
			if (info.divided_bits)
				detail += stringf(", %d on a divided clock", int(info.divided_bits));
			if (info.memories)
				detail += stringf("; %d memory write port%s", int(info.memories), info.memories == 1 ? "" : "s");
			log("    clock %-24s %6d flip-flop bits (%s)\n", cdc.domain_name(d), int(info.bits), detail);
			for (auto &divider : info.dividers)
				log("        divided clock from register %s\n", divider);
			if (info.loop_bits)
				log("        %d of them have a clock that goes through a combinational loop\n", int(info.loop_bits));
		}
		if (cdc.unknown_clock_bits() > 0)
			log("    %d flip-flop bits have a clock that could not be identified; 'cdc' and 'rdc' leave them out.\n",
			    int(cdc.unknown_clock_bits()));
		log("  %d asynchronous reset domain%s.\n", int(cdc.num_domains(true)), cdc.num_domains(true) == 1 ? "" : "s");
		for (DomainId d = 0; d < cdc.num_domains(true); d++)
			log("    reset %-24s %6d flip-flop bits\n", cdc.domain_name(d, true), int(cdc.domain(d, true).bits));
		if (cdc.no_async_reset_bits() > 0)
			log("    %-30s %6d flip-flop bits\n", "no asynchronous reset", int(cdc.no_async_reset_bits()));

		// ---- Phase 4: the checks ---------------------------------------
		log("\nPhase 4: checks.\n");
		cdc.max_depth = options.max_depth;
		cdc.conn_specs = conn_specs;
		cdc.power = power;
		cdc.run_rules(enabled, options.report_all);
		context.cdc = &cdc;
		for (auto &module_graph : graph.modules()) {
			log("Checking module %s (%d wire bits, %d graph nodes)...\n", module_graph->module()->name.unescape(),
			    int(module_graph->num_bits()), int(module_graph->nodes().size()));
			for (auto &check : checks)
				if (check->phase() == 4)
					check->run(context, *module_graph, reporter);
		}
		log("\n");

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
			reporter.write_json(out, graph, enabled);
		}

		for (auto &it : expected)
			if (reporter.count(it.first) != it.second)
				log_error("checkrtl: expected %d %s finding(s), found %d.\n", it.second, it.first, reporter.count(it.first));
		if (assert_clean && reporter.total() > 0)
			log_error("checkrtl: found %d problem(s).\n", reporter.total());
	}
} CheckRtlPass;

PRIVATE_NAMESPACE_END
