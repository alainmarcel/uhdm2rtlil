// checkrtl: SDC reader.  See sdc.h.
#include "sdc.h"

#include <cstdlib>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>

namespace checkrtl_sdc {

namespace {

// A word of a command: plain text, or a bracketed query / braced list with
// its own words.
struct Word {
	enum Kind { Text, Query, List } kind = Text;
	std::string text;        // Text
	std::vector<Word> words; // Query: `get_ports` `x`; List: the elements
};

struct Lexer {
	const std::string &s;
	size_t i = 0;
	std::string error;

	explicit Lexer(const std::string &s) : s(s) {}

	void skip_space()
	{
		while (i < s.size() && (s[i] == ' ' || s[i] == '\t'))
			i++;
	}

	// Words up to `close` (0: the end of the command).
	std::vector<Word> words(char close)
	{
		std::vector<Word> out;
		for (;;) {
			skip_space();
			if (i >= s.size()) {
				if (close != 0)
					error = std::string("missing `") + close + "`";
				return out;
			}
			char c = s[i];
			if (c == close) {
				i++;
				return out;
			}
			Word w;
			if (c == '[') {
				i++;
				w.kind = Word::Query;
				w.words = words(']');
			} else if (c == '{') {
				i++;
				w.kind = Word::List;
				w.words = words('}');
			} else if (c == '"') {
				size_t end = s.find('"', i + 1);
				if (end == std::string::npos) {
					error = "missing closing quote";
					return out;
				}
				// A quoted string is a list of its words.
				std::string inner = s.substr(i + 1, end - i - 1);
				i = end + 1;
				Lexer sub(inner);
				w.kind = Word::List;
				w.words = sub.words(0);
			} else {
				// A bus index is part of the name: `data[3]`, `u/q[0]`.
				size_t start = i;
				while (i < s.size() && s[i] != ' ' && s[i] != '\t' && s[i] != ']' && s[i] != '}' && s[i] != '{') {
					if (s[i] == '[') {
						size_t end = s.find(']', i);
						bool index = end != std::string::npos && end > i + 1 &&
							     s.find_first_not_of("0123456789:*", i + 1) == end;
						if (!index || i == start)
							break;
						i = end;
					}
					i++;
				}
				w.text = s.substr(start, i - start);
				if (w.text.empty()) {
					error = std::string("unexpected `") + s[i] + "`";
					return out;
				}
			}
			if (!error.empty())
				return out;
			out.push_back(std::move(w));
		}
	}
};

// The objects a word names: `[get_ports {a b}]`, `{a b}`, `a`.
void objects_of(const Word &w, Object::Kind kind, std::vector<Object> &out)
{
	if (w.kind == Word::Text) {
		std::string name = w.text;
		// `\[` in a name is Tcl quoting of a bus index.
		for (size_t p; (p = name.find('\\')) != std::string::npos;)
			name.erase(p, 1);
		out.push_back(Object{kind, name});
		return;
	}
	if (w.kind == Word::List) {
		for (auto &e : w.words)
			objects_of(e, kind, out);
		return;
	}
	if (w.words.empty() || w.words[0].kind != Word::Text)
		return;
	const std::string &query = w.words[0].text;
	Object::Kind k = query == "get_ports" || query == "all_inputs" ? Object::Port
			 : query == "get_pins" ? Object::Pin
			 : query == "get_nets" ? Object::Net
			 : query == "get_clocks" ? Object::Clock
						 : Object::Unknown;
	// `get_pins -filter {REF_PIN_NAME =~ S*} -of_objects <cells>`: the pins
	// of those cells with that name, `<cell>/S*`.
	std::string pin;
	if (query == "get_pins")
		for (size_t a = 1; a + 1 < w.words.size(); a++)
			if (w.words[a].kind == Word::Text && w.words[a].text == "-filter" && w.words[a + 1].kind == Word::List) {
				const std::vector<Word> &filter = w.words[a + 1].words;
				for (size_t f = 0; f + 2 < filter.size(); f++)
					if (filter[f].kind == Word::Text && filter[f].text == "REF_PIN_NAME" && filter[f + 1].kind == Word::Text &&
					    (filter[f + 1].text == "=~" || filter[f + 1].text == "==") && filter[f + 2].kind == Word::Text)
						pin = filter[f + 2].text;
			}
	for (size_t a = 1; a < w.words.size(); a++) {
		const Word &arg = w.words[a];
		if (arg.kind == Word::Text && arg.text.size() > 1 && arg.text[0] == '-' && !isdigit((unsigned char)arg.text[1])) {
			// -hierarchical, -quiet ...; -filter takes a value
			if ((arg.text == "-of_objects" || arg.text == "-of") && a + 1 < w.words.size()) {
				// The pins of cells: the cells are what is named, with
				// the name of the pin when a filter gives one.
				size_t first = out.size();
				objects_of(w.words[++a], k, out);
				if (query == "get_clocks")
					for (size_t o = first; o < out.size(); o++) {
						out[o].kind = Object::Clock;
						out[o].clocks_of = true;
					}
				if (!pin.empty())
					for (size_t o = first; o < out.size(); o++)
						out[o].name += "/" + pin;
			} else if (arg.text == "-filter" && a + 1 < w.words.size()) {
				// `get_cells -hier -filter {NAME =~ *sync_reg[0]}`: the
				// pattern is the name.
				const Word &filter = w.words[++a];
				if (query == "get_cells" && filter.kind == Word::List)
					for (size_t f = 0; f + 2 < filter.words.size(); f++)
						if (filter.words[f].kind == Word::Text && filter.words[f].text == "NAME" && filter.words[f + 1].kind == Word::Text &&
						    (filter.words[f + 1].text == "=~" || filter.words[f + 1].text == "=="))
							objects_of(filter.words[f + 2], k, out);
			}
			continue;
		}
		objects_of(arg, k, out);
	}
}

std::vector<std::string> names_of(const Word &w)
{
	std::vector<Object> objects;
	objects_of(w, Object::Clock, objects);
	std::vector<std::string> names;
	for (auto &o : objects)
		names.push_back(o.clocks_of ? kClocksOf + o.name : o.name);
	return names;
}

} // namespace

std::string load_sdc(const std::string &path, Sdc &sdc)
{
	std::ifstream in(path);
	if (!in)
		return "cannot read '" + path + "'";
	sdc.file = path;
	sdc.loaded = true;
	std::string line, command;
	int line_no = 0, command_line = 0;
	std::map<std::string, Word> variables;
	// `$a` is what `set a ...` gave it; an unknown variable stays as written.
	std::function<void(std::vector<Word> &)> substitute = [&](std::vector<Word> &words) {
		for (auto &w : words) {
			if (w.kind != Word::Text) {
				substitute(w.words);
				continue;
			}
			if (w.text.size() < 2 || w.text[0] != '$')
				continue;
			auto variable = variables.find(w.text.substr(1));
			if (variable != variables.end())
				w = variable->second;
		}
	};
	auto problem = [&](const std::string &what) { sdc.problems.push_back(path + ":" + std::to_string(command_line) + ": " + what); };
	auto run = [&]() {
		// Drop a comment that follows a command: `; # ...` or ` # ...`.
		std::string text = command;
		command.clear();
		int depth = 0;
		for (size_t i = 0; i < text.size(); i++) {
			if (text[i] == '[' || text[i] == '{')
				depth++;
			else if (text[i] == ']' || text[i] == '}')
				depth--;
			else if (depth == 0 && (text[i] == ';' || (text[i] == '#' && (i == 0 || text[i - 1] == ' ' || text[i - 1] == '\t')))) {
				text.erase(i);
				break;
			}
		}
		Lexer lexer(text);
		std::vector<Word> words = lexer.words(0);
		if (!lexer.error.empty()) {
			problem(lexer.error);
			return;
		}
		if (words.empty() || words[0].kind != Word::Text)
			return;
		substitute(words);
		if (words[0].kind != Word::Text)
			return;
		const std::string &name = words[0].text;
		if (name == "set" && words.size() == 3 && words[1].kind == Word::Text) {
			variables[words[1].text] = words[2];
			return;
		}
		auto is_option = [&](const Word &w) { return w.kind == Word::Text && w.text.size() > 1 && w.text[0] == '-' && !isdigit((unsigned char)w.text[1]); };
		if (name == "set_case_analysis") {
			if (words.size() < 3 || words[1].kind != Word::Text) {
				problem("set_case_analysis: expected a value and an object");
				return;
			}
			const std::string &value = words[1].text;
			if (value != "0" && value != "1" && value != "zero" && value != "one") {
				problem("set_case_analysis: value `" + value + "` is not used (only 0 and 1)");
				return;
			}
			std::vector<Object> objects;
			for (size_t a = 2; a < words.size(); a++)
				objects_of(words[a], Object::Unknown, objects);
			for (auto &object : objects)
				sdc.cases.push_back(CaseAnalysis{value == "1" || value == "one", object, command_line});
			return;
		}
		if (name == "create_clock" || name == "create_generated_clock") {
			Clock clock;
			clock.generated = name == "create_generated_clock";
			clock.line = command_line;
			for (size_t a = 1; a < words.size(); a++) {
				const Word &w = words[a];
				if (!is_option(w)) {
					objects_of(w, Object::Unknown, clock.objects);
					continue;
				}
				if (w.text == "-add" || w.text == "-invert" || w.text == "-combinational")
					continue;
				if (a + 1 >= words.size()) {
					problem(name + ": " + w.text + " has no value");
					return;
				}
				const Word &value = words[++a];
				if (w.text == "-name" && value.kind == Word::Text)
					clock.name = value.text;
				else if (w.text == "-period" && value.kind == Word::Text)
					clock.period = atof(value.text.c_str());
				else if (w.text == "-master_clock") {
					std::vector<std::string> master = names_of(value);
					if (!master.empty())
						clock.master = master[0];
				} else if (w.text == "-source") {
					std::vector<Object> source;
					objects_of(value, Object::Unknown, source);
					if (!source.empty())
						clock.source = source[0];
				}
				// -waveform, -divide_by, -multiply_by, -edges ...: a value, not used
			}
			if (clock.name.empty() && !clock.objects.empty())
				clock.name = clock.objects[0].name;
			if (clock.name.empty()) {
				problem(name + ": no name and no object");
				return;
			}
			sdc.clocks.push_back(std::move(clock));
			return;
		}
		if (name == "set_clock_groups") {
			ClockGroups groups;
			groups.line = command_line;
			for (size_t a = 1; a < words.size(); a++) {
				const Word &w = words[a];
				if (!is_option(w))
					continue;
				if (w.text == "-asynchronous" || w.text == "-logically_exclusive" || w.text == "-physically_exclusive")
					groups.relation = w.text.substr(1);
				else if (w.text == "-group" && a + 1 < words.size())
					groups.groups.push_back(names_of(words[++a]));
				else if (w.text == "-name" && a + 1 < words.size())
					a++;
			}
			sdc.groups.push_back(std::move(groups));
			return;
		}
		if (name == "set_bus_skew") {
			BusSkew skew;
			skew.line = command_line;
			for (size_t a = 1; a < words.size(); a++) {
				const Word &w = words[a];
				if (!is_option(w))
					continue;
				if (w.text == "-from" && a + 1 < words.size())
					objects_of(words[++a], Object::Unknown, skew.from);
				else if (w.text == "-to" && a + 1 < words.size())
					objects_of(words[++a], Object::Unknown, skew.to);
				else if (w.text == "-through" || w.text == "-comment")
					a++;
			}
			if (skew.from.empty() && skew.to.empty()) {
				problem(name + ": no -from and no -to");
				return;
			}
			sdc.bus_skews.push_back(std::move(skew));
			return;
		}
		if (name == "set_false_path" || name == "set_max_delay") {
			// Only what ends on named registers is used: `-to <cells or
			// pins>`.  A maximum delay is a cut when it replaces the
			// timing between the clocks (-datapath_only).
			PathCut cut;
			cut.line = command_line;
			bool datapath_only = false, through = false, has_from = false, has_to = false;
			std::vector<Object> from;
			for (size_t a = 1; a < words.size(); a++) {
				const Word &w = words[a];
				if (!is_option(w))
					continue;
				if (w.text == "-datapath_only")
					datapath_only = true;
				else if ((w.text == "-to" || w.text == "-rise_to" || w.text == "-fall_to") && a + 1 < words.size()) {
					has_to = true;
					objects_of(words[++a], Object::Unknown, cut.to);
				} else if ((w.text == "-from" || w.text == "-rise_from" || w.text == "-fall_from") && a + 1 < words.size()) {
					has_from = true;
					objects_of(words[++a], Object::Unknown, from);
				} else if (w.text == "-through" || w.text == "-rise_through" || w.text == "-fall_through") {
					through = true;
					a++;
				} else if (w.text == "-comment")
					a++;
			}
			bool is_cut = name == "set_false_path" || datapath_only;
			// Between clocks: both ends are clocks, or one is and the
			// other is not given.
			auto clocks_only = [](const std::vector<Object> &objects) {
				for (auto &object : objects)
					if (object.kind != Object::Clock)
						return false;
				return !objects.empty();
			};
			bool bounded = name == "set_max_delay" && datapath_only;
			cut.bounded = bounded;
			if (is_cut && !through && (has_from || has_to) && (!has_from || clocks_only(from)) && (!has_to || clocks_only(cut.to))) {
				ClockCut clocks;
				clocks.line = command_line;
				clocks.bounded = bounded;
				for (auto &object : from)
					clocks.from.push_back(object.clocks_of ? kClocksOf + object.name : object.name);
				for (auto &object : cut.to)
					clocks.to.push_back(object.clocks_of ? kClocksOf + object.name : object.name);
				sdc.clock_cuts.push_back(std::move(clocks));
				return;
			}
			std::vector<Object> registers;
			for (auto &object : cut.to)
				if (object.kind != Object::Clock && object.kind != Object::Port)
					registers.push_back(object);
			cut.to = registers;
			if (!cut.to.empty() && is_cut)
				sdc.cuts.push_back(std::move(cut));
			else
				sdc.skipped_commands++;
			return;
		}
		sdc.skipped_commands++;
	};
	while (std::getline(in, line)) {
		line_no++;
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		size_t first = line.find_first_not_of(" \t");
		if (command.empty()) {
			if (first == std::string::npos || line[first] == '#')
				continue;
			command_line = line_no;
		}
		if (!line.empty() && line.back() == '\\') {
			command += line.substr(0, line.size() - 1) + " ";
			continue;
		}
		command += line;
		run();
	}
	if (!command.empty())
		run();
	return "";
}

} // namespace checkrtl_sdc
