// checkrtl_models: plain-RTL models of vendor primitives, read in place of
// the black boxes so that the rules of checkrtl see what goes on at their
// pins (docs/models.md).
//
// A model is a file <module>.sv found on a search path, so adding one needs
// no rebuild.  The models that come with the plugin are the files of
// models/: the build copies them next to the plugin (checkrtl_models/) and
// into the share directory of yosys, and also embeds them here
// (models_builtin.inc, generated) for a plugin moved away from both.
//
// Those models are from the checkrtl_models library of wireguard-fpga
// (Chili.CHIPS*ba, BSD-3-Clause), contributed in YosysHQ/yosys#6565; each
// keeps its own header.  Their license is in LICENSE.models.  They are for
// checking only, never for synthesis or simulation of a design.

#include "kernel/yosys.h"
#include "version_guard.h"
#include <dirent.h>
#include <dlfcn.h>
#include <fstream>
#include <sstream>

USING_YOSYS_NAMESPACE
PRIVATE_NAMESPACE_BEGIN

struct EmbeddedModel {
	const char *name;
	const char *text;
};

static const EmbeddedModel embedded_models[] = {
#include "models_builtin.inc"
};

// The line `// checkrtl_model: <what the model shows>` of a model.
static std::string description_of(const std::string &text)
{
	const std::string tag = "checkrtl_model:";
	size_t at = text.find(tag);
	if (at == std::string::npos)
		return "";
	size_t from = text.find_first_not_of(" \t", at + tag.size()), to = text.find('\n', at);
	return from == std::string::npos || from >= to ? "" : text.substr(from, to - from);
}

static bool read_file(const std::string &filename, std::string &text)
{
	std::ifstream in(filename);
	if (!in)
		return false;
	std::stringstream buffer;
	buffer << in.rdbuf();
	text = buffer.str();
	return true;
}

static void split_path(const std::string &path, std::vector<std::string> &dirs)
{
	std::istringstream in(path);
	std::string dir;
	while (std::getline(in, dir, ':'))
		if (!dir.empty())
			dirs.push_back(dir);
}

// The directory the plugin was loaded from.
static std::string plugin_dir()
{
	Dl_info info;
	if (dladdr((void *)&plugin_dir, &info) == 0 || info.dli_fname == nullptr)
		return "";
	std::string file = info.dli_fname;
	size_t slash = file.rfind('/');
	return slash == std::string::npos ? "." : file.substr(0, slash);
}

// Where the models that come with the plugin are looked for.
static std::vector<std::string> installed_dirs()
{
	std::vector<std::string> dirs;
	std::string next_to = plugin_dir();
	if (!next_to.empty())
		dirs.push_back(next_to + "/checkrtl_models");
	dirs.push_back(proc_share_dirname() + "checkrtl_models");
	return dirs;
}

// The models of a directory: module name -> file.
static std::map<std::string, std::string> models_in(const std::string &dir)
{
	std::map<std::string, std::string> found;
	DIR *d = opendir(dir.c_str());
	if (d == nullptr)
		return found;
	while (struct dirent *entry = readdir(d)) {
		std::string file = entry->d_name;
		for (const char *ext : {".v", ".sv"}) { // .sv wins
			size_t n = strlen(ext);
			if (file.size() > n && file.compare(file.size() - n, n, ext) == 0)
				found[file.substr(0, file.size() - n)] = dir + "/" + file;
		}
	}
	closedir(d);
	return found;
}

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
		log("module, or a module with the blackbox attribute) is looked up.  A model is a\n");
		log("file <module>.sv (or .v) with the ports and the parameters of the block, so\n");
		log("adding one needs no rebuild.  The first of these that has it wins:\n");
		log("\n");
		log("    1. a -one-clock option;\n");
		log("    2. the -dir directories, in the order given;\n");
		log("    3. the directories of the environment variable CHECKRTL_MODELS_PATH\n");
		log("       (separated by `:`);\n");
		log("    4. the models that come with the plugin: the directory checkrtl_models\n");
		log("       next to checkrtl.so, then the one in the share directory of yosys,\n");
		log("       then the copies kept in the plugin itself.\n");
		log("\n");
		log("In a directory the file <module>.sv is taken before <module>.v.  A model\n");
		log("found earlier hides the ones of the same name found later, so a file of\n");
		log("your own replaces one that comes with the plugin.  `checkrtl_models -list`\n");
		log("shows what the search finds, and where.\n");
		log("\n");
		log("Installation: the build puts the models in <build>/checkrtl_models, next to\n");
		log("checkrtl.so, and in <prefix>/share/yosys/checkrtl_models, and the plugin in\n");
		log("<prefix>/share/yosys/plugins (so `yosys -m checkrtl` loads it).  To install\n");
		log("elsewhere copy checkrtl.so, and the directory checkrtl_models next to it;\n");
		log("without the directory the copies kept in the plugin are used.\n");
		log("\n");
		log("The design is changed: the models are for checking only, never for synthesis\n");
		log("or simulation.\n");
		log("\n");
		log("    -dir <directory>\n");
		log("        a directory of models.  May be repeated, and may be a list separated\n");
		log("        by `:`.  A directory that does not exist is skipped.\n");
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
		log("        do not use the models that come with the plugin (4).\n");
		log("\n");
		log("    -list\n");
		log("        list every model the search finds, with the file it is in, and stop.\n");
		log("\n");
		log("    -write <directory>\n");
		log("        write the models kept in the plugin as files into the directory and\n");
		log("        stop: a start for a library of your own.\n");
		log("\n");
		log("    -expect <n>\n");
		log("        fail unless exactly <n> black boxes were given a model.\n");
		log("\n");
		log("Models kept in the plugin:\n");
		for (auto &model : embedded_models)
			log("    %-14s %s\n", model.name, description_of(model.text));
		log("\n");
	}

	void execute(std::vector<std::string> args, RTLIL::Design *design) override
	{
		checkrtl_guard::require_matching_yosys("checkrtl_models");
		std::vector<std::string> dirs;
		std::map<std::string, std::string> one_clock;
		bool builtin = true, list = false;
		std::string write_dir;
		int expect = -1;
		size_t argidx;
		for (argidx = 1; argidx < args.size(); argidx++) {
			if (args[argidx] == "-dir" && argidx + 1 < args.size()) {
				split_path(args[++argidx], dirs);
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
		if (const char *env = getenv("CHECKRTL_MODELS_PATH"))
			split_path(env, dirs);
		// from here on, the directories of the models that come with the plugin
		size_t first_installed = dirs.size();
		if (builtin)
			for (auto &dir : installed_dirs())
				dirs.push_back(dir);
		if (list) {
			std::set<std::string> seen;
			for (auto &dir : dirs)
				for (auto &it : models_in(dir)) {
					std::string text;
					if (seen.insert(it.first).second && read_file(it.second, text))
						log("  %-14s %s\n  %-14s   %s\n", it.first, description_of(text), "", it.second);
				}
			if (builtin)
				for (auto &model : embedded_models)
					if (seen.insert(model.name).second)
						log("  %-14s %s\n  %-14s   kept in the plugin\n", model.name, description_of(model.text), "");
			return;
		}
		if (!write_dir.empty()) {
			for (auto &model : embedded_models) {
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
				std::string text, origin, shown;
				for (size_t i = 0; i < dirs.size() && origin.empty(); i++)
					for (const char *ext : {".sv", ".v"})
						if (origin.empty() && read_file(dirs[i] + "/" + name + ext, text)) {
							origin = dirs[i] + "/" + name + ext;
							// the same text wherever the plugin is installed
							if (i >= first_installed) {
								shown = "model that comes with the plugin (" + name + ext + ")";
								origin = "checkrtl_models/" + name + ext;
							} else {
								shown = origin;
							}
						}
				if (origin.empty() && builtin)
					for (auto &model : embedded_models)
						if (name == model.name) {
							text = model.text;
							shown = "model kept in the plugin (" + name + ".sv)";
							origin = "checkrtl_models/" + name + ".sv";
						}
				if (origin.empty())
					continue;
				// The parameters of the declaration the design read: the
				// model replaces it, and need not repeat them all.
				std::vector<RTLIL::IdString> stub_parameters;
				if (stub != nullptr)
					for (auto id : stub->avail_parameters)
						stub_parameters.push_back(id);
				std::istringstream stream(text);
				Frontend::frontend_call(design, &stream, origin, "verilog -sv -overwrite");
				RTLIL::Module *model = design->module(RTLIL::escape_id(name));
				if (model == nullptr || model->get_blackbox_attribute())
					log_cmd_error("checkrtl_models: %s does not define module %s.\n", origin, name);
				model->set_bool_attribute(design->twines().add("\\checkrtl_model"));
				log("  %-24s %s\n", name, shown);
				// A parameter of the declaration that the model does not
				// have changes nothing the model describes: the instances
				// that set it would find no module to match, so it is
				// dropped there.  One that neither has is left, and
				// `hierarchy -check` reports it.
				std::map<std::string, int> ignored;
				for (auto id : stub_parameters) {
					if (model->avail_parameters.count(id))
						continue;
					for (auto other : design->modules())
						for (auto cell : other->cells())
							if (cell->type == model->name && cell->parameters.erase(id))
								ignored[design->twines().unescaped_str(id)]++;
				}
				for (auto &it : ignored)
					log("  %-24s   parameter %s of its declaration is not in the model: ignored on %d instance%s\n", "", it.first,
					    it.second, it.second == 1 ? "" : "s");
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
