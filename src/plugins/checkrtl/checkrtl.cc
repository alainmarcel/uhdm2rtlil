// Yosys plugin: checkrtl -- structural checks on word-level RTLIL.
//
// Meant to run right after `hierarchy` and before any synthesis step, while
// the design still has its vectors, its arithmetic operators over slices and
// its processes.  It never modifies the design.
//
// Usage:
//   yosys -m checkrtl.so -p "read_verilog -sv top.sv; hierarchy -top top; checkrtl"
//
// Layout of this directory: see docs/internals.md.

#include <thread>
#include <fstream>

#include "constants.h"
#include "sdc.h"
#include "check.h"
#include "version_guard.h"

USING_YOSYS_NAMESPACE
using namespace checkrtl;

PRIVATE_NAMESPACE_BEGIN

// Constants are kept per module.  A module whose instances a test mode (or
// a case analysis) puts in different states -- a clock gate whose test
// enable is the test pin in most instances and tied to 0 in one -- would be
// in none of them: its instances are given copies of the module, one per
// state, for the time of the analysis.  The design is put back when this
// goes out of scope.
struct ModuleVariants {
	RTLIL::Design *design;
	std::vector<std::pair<RTLIL::Cell *, RTLIL::IdString>> retyped;
	std::vector<RTLIL::Module *> copies;
	int serial = 0;

	explicit ModuleVariants(RTLIL::Design *design) : design(design) {}
	~ModuleVariants()
	{
		for (auto it = retyped.rbegin(); it != retyped.rend(); ++it)
			it->first->type = it->second;
		for (auto module : copies)
			design->remove(module);
	}

	// One pass over the design.  True when a module was copied.
	bool round(const checkrtl_sdc::Sdc &sdc, size_t max_copies)
	{
		DesignGraph graph(design, design->selected_unboxed_modules());
		DesignConstants with(graph, sdc);
		if (with.seeds() == 0)
			return false;
		checkrtl_sdc::Sdc rtl_only = sdc;
		rtl_only.cases.clear();
		DesignConstants without(graph, rtl_only);
		// Per module, its instances in the order of the design.
		std::vector<RTLIL::Module *> order;
		std::map<RTLIL::Module *, std::vector<RTLIL::Cell *>> instances;
		std::vector<const ModuleGraph *> bottom_up = graph.bottom_up();
		for (auto it = bottom_up.rbegin(); it != bottom_up.rend(); ++it)
			for (auto cell : (*it)->module()->cells()) {
				RTLIL::Module *child = design->module(cell->type);
				if (child == nullptr || graph.graph(child) == nullptr || with.pins_of(cell) == nullptr)
					continue;
				if (instances.count(child) == 0)
					order.push_back(child);
				instances[child].push_back(cell);
			}
		bool changed = false;
		for (auto child : order) {
			const std::vector<RTLIL::Cell *> &cells = instances[child];
			if (cells.size() < 2)
				continue;
			// The pins the mode changes in at least one instance.
			size_t width = with.pins_of(cells[0])->size();
			std::vector<bool> mask(width, false);
			bool any = false;
			for (auto cell : cells) {
				const std::vector<uint8_t> *a = with.pins_of(cell), *b = without.pins_of(cell);
				for (size_t i = 0; i < width && i < a->size(); i++)
					if (b == nullptr || i >= b->size() || (*a)[i] != (*b)[i])
						mask[i] = any = true;
			}
			if (!any)
				continue;
			std::vector<std::vector<uint8_t>> states;
			std::vector<std::vector<RTLIL::Cell *>> members;
			for (auto cell : cells) {
				std::vector<uint8_t> state;
				const std::vector<uint8_t> *a = with.pins_of(cell);
				for (size_t i = 0; i < width && i < a->size(); i++)
					if (mask[i])
						state.push_back((*a)[i]);
				size_t k = std::find(states.begin(), states.end(), state) - states.begin();
				if (k == states.size()) {
					states.push_back(state);
					members.emplace_back();
				}
				members[k].push_back(cell);
			}
			for (size_t k = 1; k < states.size(); k++) {
				if (copies.size() >= max_copies)
					return changed;
				std::string name = strip_variant(child->name.str()) + stringf("$variant%d", ++serial);
				RTLIL::Module *copy = child->clone(design, design->twines().add(name));
				copies.push_back(copy);
				for (auto cell : members[k]) {
					retyped.push_back({cell, cell->type});
					cell->type = copy->name;
				}
				changed = true;
			}
		}
		return changed;
	}
};

// `-rule <group>`: the rules of one area, those the default runs.  `sdc`
// joins `clocks` when a constraint file is given.
const std::map<std::string, std::vector<std::string>> &rule_groups()
{
	static const std::map<std::string, std::vector<std::string>> groups = {
		{"structure",
		 {"undriven", "initonly", "unused", "combloop", "multidriven", "latch", "xsource", "stuck", "portwidth",
		  "tristate", "depth", "fsm", "dead", "casepragma", "connspec", "power"}},
		{"clocks",
		 {"cdc", "rdc", "rstsync", "clkdata", "rstclk", "rstglitch", "rstmix", "clkedge", "clkgate", "looppath",
		  "reconv", "cdcbus", "cdcdup"}},
		{"dft", {"dftclk", "dftrst", "dftx", "dftlatch", "dfttri", "dftpulse", "dftnoreset", "dftscan", "dftscore"}},
	};
	return groups;
}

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
		log("        -rule all runs every rule, including those marked 'only with\n");
		log("        -rule', which the default leaves out.\n");
		log("\n");
		log("    -rule structure | clocks | dft\n");
		log("        Run the rules of one area.  May be given with other -rule options.\n");
		for (auto &group : rule_groups()) {
			std::string label = group.first, line;
			for (auto &id : group.second) {
				if (line.size() + id.size() > 56) {
					log("        %-10s %s\n", label, line);
					label.clear();
					line.clear();
				}
				line += (line.empty() ? "" : " ") + id;
			}
			log("        %-10s %s\n", label, line);
		}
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
		log("    -mt <n>\n");
		log("        Use up to <n> threads (0 to 512, or 'max' for one per core; default\n");
		log("        1), like the Surelog option of the same name.  The graphs of the\n");
		log("        modules, the loop analysis and the module-level rules run in\n");
		log("        parallel; the report does not depend on the number of threads.\n");
		log("\n");
		log("    -clock-buffers <list>\n");
		log("        The black box cells a clock goes through: a clock behind one is\n");
		log("        the clock (or clocks) at its inputs, not a clock of its own.\n");
		log("        Shell patterns separated by commas; 'none' for none.  Default:\n");
		log("        the buffers of the common FPGA libraries (BUFG*, BUFH*, IBUFG*,\n");
		log("        CC_BUFG, SB_GB, DCCA, CLKINT, CLKBUF*, ...).\n");
		log("\n");
		log("    -clock-generators <list>\n");
		log("        The black box cells that make clocks (PLLs, clock managers): each\n");
		log("        output is a clock of its own, and with -sdc it is a clock the\n");
		log("        constraints know when a clock of the file is on a clock input of\n");
		log("        the cell (a name with CLK and without FB), as a timing tool\n");
		log("        derives it.  Shell patterns separated by commas; 'none' for none.\n");
		log("        Default: PLLE2_*, MMCME2_* (and E3, E4), rPLL, PLLVR, EHXPLLL,\n");
		log("        SB_PLL40_*, CC_PLL*, altpll, ...\n");
		log("\n");
		log("    -cdc-attr <name>\n");
		log("        The attribute that marks a register as an intended clock\n");
		log("        crossing (default ASYNC_REG; 'none' for none).  A register that\n");
		log("        captures one register of another clock, with no logic, and has\n");
		log("        it is recorded as waived instead of reported by 'cdc'.\n");
		log("\n");
		log("    -data <pattern>\n");
		log("        Registers that are data: they have no reset on purpose, and what\n");
		log("        they hold is not looked at before a reset signal says it is\n");
		log("        good.  'xctrl' does not report them as unreset_control.  A shell\n");
		log("        pattern on the register (tdata_q, *_data_q), its module\n");
		log("        (axis_register), module.register or its design name (u_a.q);\n");
		log("        may be repeated.  In the RTL: (* checkrtl_data *) on the register.\n");
		log("\n");
		log("    -testmode <port>[=0|1]\n");
		log("        A pin held at a value during scan test (default 1); may be\n");
		log("        repeated.  Propagated as a constant, and turns on the rules\n");
		log("        'dftclk', 'dftrst', 'dftx', 'dftlatch', 'dfttri', 'dftpulse',\n");
		log("        'dftnoreset', 'dftscan' and 'dftscore'.  It is an error to hold a signal at\n");
		log("        another value than a 'set_case_analysis' of the -sdc file does:\n");
		log("        those are two modes, to check in two runs.\n");
		log("\n");
		log("    -sdc <file.sdc>\n");
		log("        The constraint file of the design.  Its 'set_case_analysis' commands\n");
		log("        give the mode the design is analysed in: those signals are held at\n");
		log("        their constant, which is pushed through the logic before any\n");
		log("        analysis (a reset muxed with a scan reset then has one source).  Its\n");
		log("        'create_clock' / 'create_generated_clock' commands are what rule\n");
		log("        'sdc' compares with the clocks found in the design.\n");
		log("\n");
		log("    -max-violations <n>\n");
		log("        List at most <n> violations of each rule in the report (default 100,\n");
		log("        0 for all).  The counts and the JSON file are always complete.\n");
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
		log("        module whose name contains '_sync' is always trusted, unless it is\n");
		log("        a FIFO or holds a memory.\n");
		log("\n");
		log("    -waivers <file.json>\n");
		log("        Findings that are known and accepted.  A JSON list (or\n");
		log("        {\"waivers\": [...]}) of objects with a 'reason' and any of 'rule',\n");
		log("        'kind', 'module', 'signal', and for a crossing 'source', 'from',\n");
		log("        'to', 'instance'; '*' and '?' are wildcards.  A waived\n");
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
		checkrtl_guard::require_matching_yosys("checkrtl");
		auto checks = all_checks();
		std::set<std::string> known, enabled;
		std::map<std::string, std::string> descriptions;
		for (auto &check : checks)
			for (auto &rule : check->rules()) {
				known.insert(rule.id);
				descriptions[rule.id] = rule.description;
			}

		CheckOptions options;
		bool assert_clean = false;
		std::map<std::string, int> expected;
		std::string json_file;
		SyncModules sync_modules;
		std::vector<ConnSpec> conn_specs;
		PowerSpec power;
		std::vector<Waiver> waivers;
		int threads = 1;
		checkrtl_sdc::Sdc sdc;
		bool testmode = false, all_rules = false, clocks_group = false;
		int dftscore_modules = 5;
		std::string cdc_attr = "ASYNC_REG";
		std::vector<std::string> data_patterns;

		auto rule_arg = [&](const std::string &id) {
			if (!known.count(id))
				log_cmd_error("checkrtl: unknown rule '%s'.\n", id);
			return id;
		};

		size_t argidx;
		for (argidx = 1; argidx < args.size(); argidx++) {
			if (args[argidx] == "-rule" && argidx + 1 < args.size()) {
				if (args[argidx + 1] == "all") {
					// Every rule, those that only run when named included.
					all_rules = true;
					argidx++;
					continue;
				}
				auto group = rule_groups().find(args[argidx + 1]);
				if (group != rule_groups().end()) {
					// The rules of one area that the default runs.
					for (auto &id : group->second)
						if (known.count(id))
							enabled.insert(id);
					if (group->first == "clocks")
						clocks_group = true;
					argidx++;
					continue;
				}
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
			if (args[argidx] == "-max-violations" && argidx + 1 < args.size()) {
				options.max_listed = atoi(args[++argidx].c_str());
				continue;
			}
			if (args[argidx] == "-max-depth" && argidx + 1 < args.size()) {
				options.max_depth = atoi(args[++argidx].c_str());
				continue;
			}
			if (args[argidx] == "-testmode" && argidx + 1 < args.size()) {
				// A pin held at a value during test: a case-analysis
				// constant, like set_case_analysis of a constraint file.
				std::string pin = args[++argidx];
				checkrtl_sdc::CaseAnalysis c;
				c.value = true;
				size_t eq = pin.rfind('=');
				if (eq != std::string::npos) {
					std::string value = pin.substr(eq + 1);
					if (value != "0" && value != "1")
						log_cmd_error("checkrtl -testmode %s: the value is 0 or 1.\n", pin);
					c.value = value == "1";
					pin = pin.substr(0, eq);
				}
				c.object.name = pin;
				c.line = 0;
				sdc.cases.push_back(c);
				testmode = true;
				continue;
			}
			if (args[argidx] == "-clock-buffers" && argidx + 1 < args.size()) {
				sync_modules.clock_buffers.clear();
				std::string list = args[++argidx];
				for (size_t pos = 0; pos < list.size();) {
					size_t end = list.find_first_of(" ,", pos);
					if (end == std::string::npos)
						end = list.size();
					if (end > pos && list.substr(pos, end - pos) != "none")
						sync_modules.clock_buffers.push_back(list.substr(pos, end - pos));
					pos = end + 1;
				}
				continue;
			}
			if (args[argidx] == "-clock-generators" && argidx + 1 < args.size()) {
				sync_modules.clock_generators.clear();
				std::string list = args[++argidx];
				for (size_t pos = 0; pos < list.size();) {
					size_t end = list.find_first_of(" ,", pos);
					if (end == std::string::npos)
						end = list.size();
					if (end > pos && list.substr(pos, end - pos) != "none")
						sync_modules.clock_generators.push_back(list.substr(pos, end - pos));
					pos = end + 1;
				}
				continue;
			}
			if (args[argidx] == "-data" && argidx + 1 < args.size()) {
				data_patterns.push_back(args[++argidx]);
				continue;
			}
			if (args[argidx] == "-cdc-attr" && argidx + 1 < args.size()) {
				cdc_attr = args[++argidx];
				if (cdc_attr == "none")
					cdc_attr.clear();
				continue;
			}
			if (args[argidx] == "-dftscore-modules" && argidx + 1 < args.size()) {
				dftscore_modules = atoi(args[++argidx].c_str());
				continue;
			}
			if (args[argidx] == "-testability-measure" && argidx + 1 < args.size()) {
				std::string measure = args[++argidx];
				if (measure != "entropy" && measure != "scoap")
					log_cmd_error("checkrtl -testability-measure: entropy or scoap, not '%s'.\n", measure);
				options.testability_scoap = measure == "scoap";
				continue;
			}
			if (args[argidx] == "-testability-points" && argidx + 1 < args.size()) {
				options.testability_points = atoi(args[++argidx].c_str());
				continue;
			}
			if (args[argidx] == "-max-pins" && argidx + 1 < args.size()) {
				options.max_pins = atoi(args[++argidx].c_str());
				continue;
			}
			if (args[argidx] == "-mt" && argidx + 1 < args.size()) {
				std::string value = args[++argidx];
				int hardware = int(std::thread::hardware_concurrency());
				threads = value == "max" ? std::max(1, hardware) : atoi(value.c_str());
				if (threads < 0 || threads > 512)
					log_cmd_error("checkrtl -mt: the number of threads is 0 to 512, or `max`.\n");
				continue;
			}
			if (args[argidx] == "-sdc" && argidx + 1 < args.size()) {
				std::string error = checkrtl_sdc::load_sdc(args[++argidx], sdc);
				if (!error.empty())
					log_cmd_error("checkrtl -sdc: %s.\n", error);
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

		// A rule about a file that was not given has nothing to say.
		if (clocks_group && sdc.loaded)
			enabled.insert("sdc");

		if (all_rules) {
			enabled = known;
			if (!sdc.loaded)
				enabled.erase("sdc");
		} else if (enabled.empty()) {
			enabled = known;
			// Rules of style, or with many findings on sound designs: only
			// when they are named.
			enabled.erase("oneclock");
			enabled.erase("cdcpulse");
			enabled.erase("rstenable");
			enabled.erase("xctrl");
			enabled.erase("rststyle");
			enabled.erase("testability");
			if (!testmode) {
				enabled.erase("dftscan");
				enabled.erase("dftclk");
				enabled.erase("dftrst");
				enabled.erase("dftx");
				enabled.erase("dftscore");
				enabled.erase("dftlatch");
				enabled.erase("dfttri");
				enabled.erase("dftpulse");
				enabled.erase("dftnoreset");
			}
			// A rule about a file that was not given has nothing to say.
			if (!sdc.loaded)
				enabled.erase("sdc");
		}

		log_header(design, "Executing CHECKRTL pass (structural checks on RTLIL).\n");
		Reporter reporter;
		reporter.set_waivers(waivers);
		reporter.set_cdc_attr(cdc_attr);

		// ---- Phase 1: the design-level graph --------------------------
		// Connectivity of every module, what is observable from the top of
		// the design, and the combinational dependencies, where a child
		// instance stands as its own input-to-output dependencies.
		log("\nPhase 1: building the design graph.\n");
		Profile &profile = Profile::get();
		profile.start();
		set_thread_count(threads);
		ModuleVariants variants(design);
		if (!sdc.cases.empty()) {
			const size_t max_copies = 4096;
			for (int pass = 0; pass < 32 && variants.round(sdc, max_copies); pass++)
				;
			if (!variants.copies.empty())
				log("  %d module cop%s for instances that the mode puts in different states%s.\n", int(variants.copies.size()),
				    variants.copies.size() == 1 ? "y" : "ies", variants.copies.size() >= max_copies ? " (limit reached)" : "");
			profile.lap("1 module variants");
		}
		DesignGraph graph(design, design->selected_unboxed_modules());
		profile.lap("1 connectivity graph");
		DesignLiveness liveness(graph);
		profile.lap("1 liveness");
		// The mode the constraints put the design in, before any analysis
		// of its logic.
		// The constants of the RTL itself are always propagated: a parameter
		// folded into `FALL_THROUGH & push_i` cuts what depends on `push_i`
		// there, with or without a constraint file.
		std::unique_ptr<DesignConstants> constants = std::make_unique<DesignConstants>(graph, sdc);
		if (!constants->conflict().empty())
			log_cmd_error("checkrtl: %s: these are two modes of the design. Check each mode in a run of its own, with the "
				      "constraint file of that mode.\n",
				      constants->conflict());
		if (constants->constant_nets() > 0)
			graph.set_constants(constants.get());
		if (testmode && !sdc.loaded) {
			for (auto &note : constants->notes())
				log_warning("checkrtl: %s\n", note.text);
			log("  test mode: %d bit%s held, %d net%s constant.\n", int(constants->seeds()), constants->seeds() == 1 ? "" : "s",
			    int(constants->constant_nets()), constants->constant_nets() == 1 ? "" : "s");
		}
		if (sdc.loaded) {
			for (auto &problem : sdc.problems)
				log_warning("checkrtl -sdc: %s\n", problem);
			for (auto &note : constants->notes())
				log_warning("checkrtl -sdc: %s\n", note.text);
			log("  %s: %d case-analysis bit%s applied, %d net%s constant; %d clock%s; %d other command%s not used.\n", sdc.file,
			    int(constants->seeds()), constants->seeds() == 1 ? "" : "s", int(constants->constant_nets()),
			    constants->constant_nets() == 1 ? "" : "s", int(sdc.clocks.size()), sdc.clocks.size() == 1 ? "" : "s",
			    sdc.skipped_commands, sdc.skipped_commands == 1 ? "" : "s");
			profile.lap("1 case analysis");
		}
		DesignCombGraph comb(graph);
		profile.lap("1 combinational graph");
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
		profile.lap("2 loop analysis");
		CheckContext context{graph, liveness, &comb, &loops, nullptr, enabled, options};
		for (auto &module_graph : graph.modules())
			for (auto &check : checks)
				if (check->phase() == 2)
					check->run(context, *module_graph, reporter);
		profile.lap("2 combloop");
		log("  %d combinational loop%s in %d module%s%s.\n", int(loops.num_loops()), loops.num_loops() == 1 ? "" : "s",
		    int(loops.num_modules_with_loops()), loops.num_modules_with_loops() == 1 ? "" : "s",
		    loops.num_loops() ? "; the nodes on them are marked on the graph" : "");

		// ---- Phase 3: clock and reset tracing --------------------------
		// The design is elaborated, and every clock and asynchronous reset
		// is traced to the root it comes from.
		log("\nPhase 3: clock and reset tracing.\n");
		DesignSeq seq(graph, comb, sync_modules);
		profile.lap("3 registers");
		DesignCdc cdc(graph, seq);
		profile.lap("3 elaboration and tracing");
		log("  %d instance%s, %d flip-flop bits, %d clock domain%s, %d asynchronous and %d synchronous reset%s.\n",
		    int(cdc.instances().size()), cdc.instances().size() == 1 ? "" : "s", int(cdc.register_bits()), int(cdc.num_domains()),
		    cdc.num_domains() == 1 ? "" : "s", int(cdc.num_domains(true)), int(cdc.sync_resets().size()),
		    cdc.sync_resets().size() == 1 ? "" : "s");
		// Flip-flops of a technology library (FDRE, SB_DFF, a standard
		// cell) are cells with no description: their clock pin is not
		// known, they are in no clock domain, and a report with no
		// violation would read like a clean design.
		{
			size_t mapped = 0;
			std::set<std::string> types;
			for (auto module : design->selected_modules())
				for (auto cell : module->cells()) {
					if (!cell->type.isPublic())
						continue;
					RTLIL::Module *definition = design->module(cell->type);
					if (definition != nullptr && !definition->get_blackbox_attribute())
						continue;
					bool has_d = false, has_q = false, has_clock = false;
					for (auto &conn : cell->connections()) {
						std::string port = module->twines().unescaped_str(conn.first);
						for (auto &ch : port)
							ch = char(toupper(ch));
						has_d = has_d || port == "D" || port == "DI";
						has_q = has_q || port == "Q" || port == "QN" || port == "Q_N";
						has_clock = has_clock || port == "C" || port == "CLK" || port == "CK" || port == "CP" || port == "CLOCK" ||
							    port == "G" || port == "GATE";
					}
					if (has_d && has_q && has_clock) {
						mapped++;
						if (types.size() < 4)
							types.insert(cell->type.unescape());
					}
				}
			if (mapped > 0) {
				std::string names;
				for (auto &type : types)
					names += (names.empty() ? "" : ", ") + type;
				log_warning("checkrtl: %d cell%s with no description look%s like flip-flops of a technology library (%s%s): "
					    "their clock is not known, so they are in no clock domain and the clock, reset and crossing rules do "
					    "not see them. Run checkrtl before technology mapping, or read a model of these cells.\n",
					    int(mapped), mapped == 1 ? "" : "s", mapped == 1 ? "s" : "", names, types.size() == 4 ? " ..." : "");
			}
		}

		// ---- Phase 4: the checks ---------------------------------------
		log("\nPhase 4: checks.\n");
		cdc.max_depth = options.max_depth;
		cdc.data_patterns = data_patterns;
		cdc.testmode = testmode;
		cdc.dftscore_modules = dftscore_modules;
		cdc.conn_specs = conn_specs;
		if (sdc.loaded) {
			cdc.sdc = &sdc;
			cdc.sdc_design = &graph;
			cdc.sdc_summary = stringf("%d clock%s, %d case-analysis bit%s (%d net%s constant)", int(sdc.clocks.size()),
						  sdc.clocks.size() == 1 ? "" : "s", int(constants->seeds()), constants->seeds() == 1 ? "" : "s",
						  int(constants->constant_nets()), constants->constant_nets() == 1 ? "" : "s");
			for (auto &problem : sdc.problems)
				cdc.sdc_notes.push_back(problem);
			// The constraints are the reference: a constant that cannot be
			// applied to the design is an error of rule `sdc`.
			if (enabled.count("sdc"))
				for (auto &note : constants->notes())
					cdc.sdc_errors.push_back({"case_analysis", note.object, note.text});
		}
		cdc.power = power;
		cdc.run_rules(enabled, options.report_all);
		// Errors of the constraints that are on no signal of the design.
		for (auto &module_graph : graph.modules())
			if (graph.instances_of(module_graph->module()).empty()) {
				for (auto &error : cdc.sdc_errors) {
					Finding f{"sdc", error.kind, module_graph->module(), nullptr, 0, 0, error.text, {}, error.object, 1, 1};
					reporter.report(std::move(f));
				}
				break;
			}
		context.cdc = &cdc;
		for (auto &module_graph : graph.modules())
			log("Checking module %s (%d wire bits, %d graph nodes)...\n", module_graph->module()->name.unescape(),
			    int(module_graph->num_bits()), int(module_graph->nodes().size()));
		if (thread_count() > 1) {
			// A module check reads the graphs and reports: the modules
			// are independent, and the report is sorted afterwards.
			parallel_for(graph.modules().size(), [&](size_t i) {
				for (auto &check : checks)
					if (check->phase() == 4)
						check->run(context, *graph.modules()[i], reporter);
			});
			profile.lap("4 module rules");
		} else {
			for (auto &module_graph : graph.modules())
				for (auto &check : checks)
					if (check->phase() == 4) {
						check->run(context, *module_graph, reporter);
						profile.lap("4 " + check->rules()[0].id);
					}
		}
		std::map<std::string, std::string> ran;
		for (auto &id : enabled)
			ran[id] = descriptions[id];
		reporter.print(ran, &cdc, options.max_listed);
		profile.lap("report");
		for (auto &id : enabled) {
			design->scratchpad_set_int("checkrtl." + id, reporter.count(id));
			design->scratchpad_set_int("checkrtl." + id + ".waived", reporter.waived(id));
		}
		// One warning for the whole run: the report above has the details.
		if (reporter.total() > 0)
			log_warning("checkrtl: %d violation%s.\n", reporter.total(), reporter.total() == 1 ? "" : "s");
		// A waiver that covers nothing is stale, or misspelt.
		for (auto &w : reporter.waivers())
			if (w.used == 0 && (w.rule.find_first_of("*?") != std::string::npos || enabled.count(w.rule)))
				log_warning("checkrtl: waiver {rule: %s, kind: %s, module: %s, signal: %s} covers no finding.\n", w.rule, w.kind,
					    w.module, w.signal);

		if (!json_file.empty()) {
			std::ofstream out(json_file);
			if (!out)
				log_cmd_error("checkrtl: cannot write '%s'.\n", json_file);
			reporter.write_json(out, graph, ran, &cdc);
		}

		profile.lap("json");
		profile.print();

		for (auto &it : expected)
			if (reporter.count(it.first) != it.second)
				log_error("checkrtl: expected %d %s finding(s), found %d.\n", it.second, it.first, reporter.count(it.first));
		if (assert_clean && reporter.total() > 0)
			log_error("checkrtl: found %d problem(s).\n", reporter.total());
	}
} CheckRtlPass;

PRIVATE_NAMESPACE_END
