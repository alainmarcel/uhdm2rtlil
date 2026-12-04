// checkrtl_models: plain-RTL models of vendor primitives, read in place of
// the black boxes so that the rules of checkrtl see what goes on at their
// pins (docs/models.md).
//
// The built-in models below are from the checkrtl_models library of
// wireguard-fpga (Chili.CHIPS*ba, BSD-3-Clause), contributed in
// YosysHQ/yosys#6565; each keeps its own header.  Their license is in
// LICENSE.models.  They are for checking
// only, never for synthesis or simulation of a design.

#include "kernel/yosys.h"
#include <fstream>
#include <sstream>

USING_YOSYS_NAMESPACE
PRIVATE_NAMESPACE_BEGIN

struct BuiltinModel {
	const char *name;
	const char *what;
	const char *text;
};

static const BuiltinModel builtin_models[] = {
	{"BUFGMUX", "the output has the clocks of both inputs; a select from another clock is a finding",
	 R"SV(// SPDX-FileCopyrightText: 2026 Chili.CHIPS*ba
//
// SPDX-License-Identifier: BSD-3-Clause
//
// BUFGMUX in plain RTL for checkrtl: a
// glitch-free clock multiplexer. With it instead of a black box, the checker
// sees that the output has the clocks of both inputs, and that both clocks
// sample the select.
//
// Each clock has an enable in a latch that is open while that clock is low, and
// goes on only after the other one is off. S is sampled with no synchronizer,
// so a select from another clock is a finding. It must hold for a few clocks of
// both inputs. The primitive switches on its clock enables, whose missed setup can
// glitch the output (UG953, BUFGCTRL): the model never does, so only the finding on
// S says it. CLK_SEL_TYPE is not modeled ("SYNC", the default).

module BUFGMUX #(
    parameter CLK_SEL_TYPE = "SYNC"
) (
    input  logic I0,
    input  logic I1,
    input  logic S,
    output logic O
);

  logic s0 = 1'b0, s1 = 1'b0;  // the select, as each clock samples it
  logic on0_m = 1'b1, on0 = 1'b1;  // clock 0 is on, as clock 1 sees it
  logic on1_m = 1'b0, on1 = 1'b0;  // clock 1 is on, as clock 0 sees it
  logic en0, en1;  // which clock is on
  logic run0 = 1'b1, run1 = 1'b0;  // en0, en1 from a flop, for the other clock

  always_ff @(posedge I0) begin
    s0    <= S;
    run0  <= ~s0 & ~on1;
    on1_m <= run1;
    on1   <= on1_m;
  end

  always_ff @(posedge I1) begin
    s1    <= S;
    run1  <= s1 & ~on0;
    on0_m <= run0;
    on0   <= on0_m;
  end

  always_latch if (!I0) en0 = ~s0 & ~on1;
  always_latch if (!I1) en1 = s1 & ~on0;

  assign O = (I0 & en0) | (I1 & en1);

endmodule
)SV"},
	{"BUFGMUX_CTRL", "the output has the clocks of both inputs; its select may come from any clock",
	 R"SV(// SPDX-FileCopyrightText: 2026 Chili.CHIPS*ba
//
// SPDX-License-Identifier: BSD-3-Clause
//
// BUFGMUX_CTRL in plain RTL for checkrtl: the
// clock multiplexer whose select may change at any time (UG472). With it instead
// of a black box, the checker sees that the output has the clocks of both inputs,
// and accepts a select from a flop of any clock.
//
// Each clock has an enable in a latch that is open while that clock is low, after
// a two-flop synchronizer of S. The primitive has no such flops: they stand for
// its guarantee, the difference from BUFGMUX, whose select from another clock
// stays a finding. The wait of one clock for the other is left out: it changes no
// crossing. So this is no simulation model, unlike BUFGMUX.sv.

module BUFGMUX_CTRL (
    input  logic I0,
    input  logic I1,
    input  logic S,
    output logic O
);

  logic s0_m, s0;  // the select, synchronized to each clock
  logic s1_m, s1;
  logic en0, en1;  // which clock is on

  always_ff @(posedge I0) begin
    s0_m <= S;
    s0   <= s0_m;
  end

  always_ff @(posedge I1) begin
    s1_m <= S;
    s1   <= s1_m;
  end

  always_latch if (!I0) en0 = ~s0;
  always_latch if (!I1) en1 = s1;

  assign O = (I0 & en0) | (I1 & en1);

endmodule
)SV"},
	{"ODDR", "data or enable from another clock; an asynchronous set or reset made in logic",
	 R"SV(// SPDX-FileCopyrightText: 2026 Chili.CHIPS*ba
//
// SPDX-License-Identifier: BSD-3-Clause
//
// ODDR in plain RTL for checkrtl. With it instead
// of a black box, the checker sees that C samples D1, D2 and CE, and that R and
// S are asynchronous unless SRTYPE is "SYNC".
//
// D2 is sampled on the rising edge too, as in "SAME_EDGE"; the falling edge of
// "OPPOSITE_EDGE", the IS_*_INVERTED parameters and the timing of Q are not
// modeled: they change the edge, not the clock.

module ODDR #(
    parameter DDR_CLK_EDGE = "OPPOSITE_EDGE",
    parameter INIT = 1'b0,
    parameter IS_C_INVERTED = 1'b0,
    parameter IS_D1_INVERTED = 1'b0,
    parameter IS_D2_INVERTED = 1'b0,
    parameter SRTYPE = "SYNC"
) (
    output logic Q,
    input  logic C,
    input  logic CE,
    input  logic D1,
    input  logic D2,
    input  logic R,
    input  logic S
);

  // one copy of the two flops for R and one for S: read_slang takes one
  // asynchronous reset per flop
  logic [1:0] r_q, s_q;

  if (SRTYPE == "ASYNC") begin : g_async
    always_ff @(posedge C or posedge R) begin
      if (R) r_q <= 2'b00;
      else if (CE) r_q <= {D2, D1};
    end
    always_ff @(posedge C or posedge S) begin
      if (S) s_q <= 2'b11;
      else if (CE) s_q <= {D2, D1};
    end
  end
  else begin : g_sync
    always_ff @(posedge C) begin
      if (R) r_q <= 2'b00;
      else if (CE) r_q <= {D2, D1};
      if (S) s_q <= 2'b11;
      else if (CE) s_q <= {D2, D1};
    end
  end

  assign Q = C ? (r_q[0] & s_q[0]) : (r_q[1] & s_q[1]);

endmodule
)SV"},
	{"STARTUPE2", "EOS comes from the configuration clock: used without a synchronizer it is a finding",
	 R"SV(// SPDX-FileCopyrightText: 2026 Chili.CHIPS*ba
//
// SPDX-License-Identifier: BSD-3-Clause
//
// STARTUPE2 in plain RTL for checkrtl. With it
// instead of a black box, the checker sees that EOS comes from a flop of the
// configuration clock, which is asynchronous to every clock of the design.
//
// Only EOS is modeled. The other inputs are not sampled here (USRCCLKO is the
// CCLK pin), the other outputs are 0.

(* blackbox *)
module STARTUPE2_config (
    output logic clk,
    output logic done
);
endmodule

module STARTUPE2 #(
    parameter PROG_USR = "FALSE",
    parameter SIM_CCLK_FREQ = "0.0"
) (
    output logic CFGCLK,
    output logic CFGMCLK,
    output logic EOS,
    output logic PREQ,
    input  logic CLK,
    input  logic GSR,
    input  logic GTS,
    input  logic KEYCLEARB,
    input  logic PACK,
    input  logic USRCCLKO,
    input  logic USRCCLKTS,
    input  logic USRDONEO,
    input  logic USRDONETS
);

  logic cfg_clk, done;

  STARTUPE2_config u_config (
      .clk  (cfg_clk),
      .done (done)
  );

  always_ff @(posedge cfg_clk) EOS <= done;

  assign CFGCLK  = 1'b0;
  assign CFGMCLK = 1'b0;
  assign PREQ    = 1'b0;

endmodule
)SV"},
};

// A black box with one clock, as a clocked shell made from its ports: every
// input bit is captured by a flop of that clock and every output bit comes
// from one.  What goes on in between is not modeled: each output follows all
// the inputs.  A crossing at its pins is then seen.
static void make_shell(RTLIL::Design *design, RTLIL::Module *module, const std::string &clock_port)
{
	RTLIL::Wire *clock = module->wire(RTLIL::escape_id(clock_port));
	if (clock == nullptr || !clock->port_input || clock->port_output || clock->width != 1)
		log_cmd_error("checkrtl_models -one-clock: module %s has no 1-bit input port '%s'.\n", module->name.unescape(), clock_port);
	RTLIL::SigSpec inputs, outputs;
	for (auto id : module->ports) {
		RTLIL::Wire *wire = module->wire(id);
		if (wire->port_input && wire->port_output)
			log_cmd_error("checkrtl_models -one-clock: module %s has an inout port (%s): write a model of it instead.\n",
				      module->name.unescape(), wire->name.unescape());
		if (wire->port_input && wire != clock)
			inputs.append(wire);
		if (wire->port_output)
			outputs.append(wire);
	}
	module->set_bool_attribute(ID::blackbox, false);
	module->set_bool_attribute(ID::whitebox, false);
	module->attributes.erase(ID::blackbox);
	module->attributes.erase(ID::whitebox);
	module->set_bool_attribute(design->twines().add("\\checkrtl_model"));
	module->avail_parameters.clear();
	module->parameter_default_values.clear();
	if (inputs.size() > 0 && outputs.size() > 0) {
		RTLIL::Wire *shell_i = module->addWire(RTLIL::escape_id("shell_i"), inputs.size());
		RTLIL::Wire *shell_o = module->addWire(RTLIL::escape_id("shell_o"), outputs.size());
		module->addDff(NEW_ID, clock, inputs, shell_i);
		RTLIL::SigSpec mix = module->ReduceXor(NEW_ID, shell_i);
		module->addDff(NEW_ID, clock, RTLIL::SigSpec(mix, outputs.size()), shell_o);
		module->connect(outputs, shell_o);
	} else if (outputs.size() > 0) {
		RTLIL::Wire *shell_o = module->addWire(RTLIL::escape_id("shell_o"), outputs.size());
		module->addDff(NEW_ID, clock, shell_o, shell_o);
		module->connect(outputs, shell_o);
	} else if (inputs.size() > 0) {
		RTLIL::Wire *shell_i = module->addWire(RTLIL::escape_id("shell_i"), inputs.size());
		module->addDff(NEW_ID, clock, inputs, shell_i);
	}
	module->fixup_ports();
	// The shell has the ports of the declaration and no parameter: an
	// instance that sets some would not find a module to match.
	for (auto other : design->modules())
		for (auto cell : other->cells())
			if (cell->type == module->name)
				cell->parameters.clear();
}

struct CheckRtlModelsPass : public Pass {
	CheckRtlModelsPass() : Pass("checkrtl_models", "read plain-RTL models of black boxes, for checkrtl") {}

	void help() override
	{
		log("\n");
		log("    checkrtl_models [options]\n");
		log("\n");
		log("A vendor primitive or a generated core is a black box to checkrtl: a clock\n");
		log("crossing into one is not seen.  This command gives such a block a small\n");
		log("plain-RTL model, read in place of the black box; the rules of checkrtl then\n");
		log("work on it unchanged.  Run it after the design is read and before\n");
		log("`hierarchy`:\n");
		log("\n");
		log("    read_verilog -sv top.sv; checkrtl_models; hierarchy -check -top top; checkrtl\n");
		log("\n");
		log("Every cell type that the design instantiates and has no description of (no\n");
		log("module, or a module with the blackbox attribute) is looked up, in this order:\n");
		log("a -one-clock option, a file <name>.sv or <name>.v in a -dir directory, the\n");
		log("built-in models.  The design is changed: the models are for checking only,\n");
		log("never for synthesis or simulation.\n");
		log("\n");
		log("    -dir <directory>\n");
		log("        a directory of models, one file <module>.sv (or .v) per black box,\n");
		log("        with the ports and the parameters of the block.  May be repeated;\n");
		log("        the first directory that has the file wins, before the built-in ones.\n");
		log("\n");
		log("    -one-clock <module> <clock port>\n");
		log("        the block has one clock: make a clocked shell from the ports of its\n");
		log("        declaration (a blackbox module of the design).  Every input is\n");
		log("        captured by a flop of that clock and every output comes from one.\n");
		log("        The parameters of its instances are dropped.  May be repeated.\n");
		log("\n");
		log("    -one-clock-file <file>\n");
		log("        the same from a file: one `<module> <clock port>` per line, `#`\n");
		log("        starts a comment.\n");
		log("\n");
		log("    -no-builtin\n");
		log("        do not use the built-in models.\n");
		log("\n");
		log("    -list\n");
		log("        list the built-in models and stop.\n");
		log("\n");
		log("    -write <directory>\n");
		log("        write the built-in models as files into the directory and stop: a\n");
		log("        start for a library of your own.\n");
		log("\n");
		log("    -expect <n>\n");
		log("        fail unless exactly <n> black boxes were given a model.\n");
		log("\n");
		log("Built-in models:\n");
		for (auto &model : builtin_models)
			log("    %-14s %s\n", model.name, model.what);
		log("\n");
	}

	void execute(std::vector<std::string> args, RTLIL::Design *design) override
	{
		std::vector<std::string> dirs;
		std::map<std::string, std::string> one_clock;
		bool builtin = true, list = false;
		std::string write_dir;
		int expect = -1;
		size_t argidx;
		for (argidx = 1; argidx < args.size(); argidx++) {
			if (args[argidx] == "-dir" && argidx + 1 < args.size()) {
				dirs.push_back(args[++argidx]);
				continue;
			}
			if (args[argidx] == "-one-clock" && argidx + 2 < args.size()) {
				one_clock[args[argidx + 1]] = args[argidx + 2];
				argidx += 2;
				continue;
			}
			if (args[argidx] == "-one-clock-file" && argidx + 1 < args.size()) {
				std::string filename = args[++argidx];
				std::ifstream in(filename);
				if (!in)
					log_cmd_error("checkrtl_models: cannot read '%s'.\n", filename);
				std::string line;
				while (std::getline(in, line)) {
					std::istringstream words(line.substr(0, line.find('#')));
					std::string module, port, more;
					if (!(words >> module))
						continue;
					if (!(words >> port) || (words >> more))
						log_cmd_error("checkrtl_models: %s: expected `<module> <clock port>`, got '%s'.\n", filename, line);
					one_clock[module] = port;
				}
				continue;
			}
			if (args[argidx] == "-no-builtin") {
				builtin = false;
				continue;
			}
			if (args[argidx] == "-list") {
				list = true;
				continue;
			}
			if (args[argidx] == "-write" && argidx + 1 < args.size()) {
				write_dir = args[++argidx];
				continue;
			}
			if (args[argidx] == "-expect" && argidx + 1 < args.size()) {
				expect = atoi(args[++argidx].c_str());
				continue;
			}
			break;
		}
		extra_args(args, argidx, design, false);

		log_header(design, "Executing CHECKRTL_MODELS pass (models of black boxes, for checkrtl).\n");
		if (list) {
			for (auto &model : builtin_models)
				log("  %-14s %s\n", model.name, model.what);
			return;
		}
		if (!write_dir.empty()) {
			for (auto &model : builtin_models) {
				std::string filename = write_dir + "/" + model.name + ".sv";
				std::ofstream out(filename);
				if (!out)
					log_cmd_error("checkrtl_models: cannot write '%s'.\n", filename);
				out << model.text;
				log("  wrote %s\n", filename);
			}
			return;
		}

		std::set<std::string> done, unused_shells;
		for (auto &it : one_clock)
			unused_shells.insert(it.first);
		int modeled = 0;
		for (int round = 0; round < 16; round++) {
			// The cell types with no description, by name.
			std::set<std::string> wanted;
			for (auto module : design->modules()) {
				if (module->get_blackbox_attribute())
					continue;
				for (auto cell : module->cells()) {
					if (!cell->type.isPublic())
						continue;
					RTLIL::Module *definition = design->module(cell->type);
					if (definition == nullptr || definition->get_blackbox_attribute())
						wanted.insert(cell->type.unescape());
				}
			}
			bool changed = false;
			for (auto &name : wanted) {
				if (!done.insert(name).second)
					continue;
				RTLIL::Module *stub = design->module(RTLIL::escape_id(name));
				auto shell = one_clock.find(name);
				if (shell != one_clock.end()) {
					if (stub == nullptr)
						log_cmd_error("checkrtl_models -one-clock: there is no declaration of module %s to take its ports from: read "
							      "one (a module with the blackbox attribute) first.\n",
							      name);
					make_shell(design, stub, shell->second);
					unused_shells.erase(name);
					log("  %-24s a clocked shell, clock %s\n", name, shell->second);
					modeled++;
					changed = true;
					continue;
				}
				std::string text, origin;
				for (auto &dir : dirs) {
					for (const char *ext : {".sv", ".v"}) {
						std::ifstream in(dir + "/" + name + ext);
						if (!in)
							continue;
						std::stringstream buffer;
						buffer << in.rdbuf();
						text = buffer.str();
						origin = dir + "/" + name + ext;
						break;
					}
					if (!origin.empty())
						break;
				}
				if (origin.empty() && builtin)
					for (auto &model : builtin_models)
						if (name == model.name) {
							text = model.text;
							origin = "built-in model " + name;
						}
				if (origin.empty())
					continue;
				std::istringstream stream(text);
				Frontend::frontend_call(design, &stream, origin, "verilog -sv -overwrite");
				RTLIL::Module *model = design->module(RTLIL::escape_id(name));
				if (model == nullptr || model->get_blackbox_attribute())
					log_cmd_error("checkrtl_models: %s does not define module %s.\n", origin, name);
				model->set_bool_attribute(design->twines().add("\\checkrtl_model"));
				log("  %-24s %s\n", name, origin);
				modeled++;
				changed = true;
			}
			if (!changed)
				break;
		}
		for (auto &name : unused_shells)
			log_warning("checkrtl_models -one-clock: the design instantiates no black box named %s.\n", name);
		log("  %d black box%s given a model.\n", modeled, modeled == 1 ? "" : "es");
		if (expect >= 0 && expect != modeled)
			log_cmd_error("checkrtl_models: expected %d model%s, read %d.\n", expect, expect == 1 ? "" : "s", modeled);
	}
} CheckRtlModelsPass;

PRIVATE_NAMESPACE_END
