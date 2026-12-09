// checkrtl: the part of an SDC file the checker uses.
//
// SDC is the constraint file a design is synthesized and timed with.  It is
// Tcl; this reader takes the commands as they are usually written (one per
// line, `\` to continue, `[get_ports x]` / `[get_pins u_a/x]` object
// queries, `{a b}` lists) and does not run Tcl: no loops, no procedures, no
// expressions.  A variable is read when it is set to a word, a list or a
// query (`set a [get_clocks clk_a]`) and used as `$a`.  A command it does
// not use is counted and skipped.
//
//   set_case_analysis <0|1> <objects>      a signal held at a constant: the
//                                          mode the design is analysed in
//                                          (`test_en = 0`).  See constants.h.
//   create_clock [-name n] [-period p] <objects>
//   create_generated_clock [-name n] -source <object> <objects>
//                                          the clocks the constraints know:
//                                          rule `sdc` compares them with the
//                                          clocks found in the design.
//   set_clock_groups -asynchronous -group {a b} -group {c}
//                                          read and kept for that rule.
//   set_false_path -to <objects>
//   set_max_delay -datapath_only <d> -to <objects>
//                                          a path the constraints do not time
//                                          as synchronous: a crossing that
//                                          ends on such a register is one the
//                                          file declares.
//   set_false_path -from [get_clocks a] -to [get_clocks b]
//   set_max_delay -datapath_only <d> -from [get_clocks a] -to [get_clocks b]
//                                          the same for every path from the
//                                          one clock to the other.  Unlike a
//                                          false path, it still BOUNDS the
//                                          delay (and so the skew between
//                                          the bits of a bus).
//   set_bus_skew -from <objects> -to <objects> <d>
//                                          bounds the skew between the bits
//                                          of a bus that crosses clocks (the
//                                          Gray pointers of an async FIFO).
#ifndef CHECKRTL_SDC_H
#define CHECKRTL_SDC_H

#include <string>
#include <vector>

namespace checkrtl_sdc {

// One object named in a command.
struct Object {
	enum Kind { Port, Pin, Net, Clock, Unknown } kind = Unknown;
	std::string name; // `clk`, `u_a/u_b/q`, `data[3]`
	// `get_clocks -of_objects <pin, port or net>`: the clocks on `name`,
	// known once the clocks are found in the design.
	bool clocks_of = false;
};

struct CaseAnalysis {
	bool value = false;
	Object object;
	int line = 0;
};

struct Clock {
	std::string name;            // -name, or the first object
	std::vector<Object> objects; // where it is defined; empty for a virtual clock
	bool generated = false;
	Object source; // -source of a generated clock
	std::string master; // -master_clock: the one clock on the source it comes from
	double period = 0;
	int line = 0;
	// For a clock the checker derived at the output of a clock generator:
	// the clock of the file at its input.  -1 otherwise.
	int derived_from = -1;
};

// In a list of clock names, `get_clocks -of_objects x` is kept as this
// character and `x` until the design says which clocks are on `x`.
const char kClocksOf = '\x01';

struct ClockGroups {
	std::string relation; // asynchronous, logically_exclusive, physically_exclusive
	std::vector<std::vector<std::string>> groups;
	int line = 0;
};

// The end points of `set_false_path -to` or `set_max_delay -datapath_only -to`.
struct PathCut {
	std::vector<Object> to; // registers, by cell (`sync_reg[0]`) or by data pin (`sync_reg[0]/D`)
	bool bounded = false;   // set_max_delay -datapath_only: cut, but the delay stays bounded
	int line = 0;
};

// `set_false_path -from [get_clocks a] -to [get_clocks b]`: what goes from a
// clock of `from` to a clock of `to` is not timed.  An empty side is every
// clock.
struct ClockCut {
	std::vector<std::string> from, to;
	bool bounded = false; // set_max_delay -datapath_only, not set_false_path
	int line = 0;
};

// `set_bus_skew -from <objects> -to <objects> <d>`: the skew between the bits
// of what goes from `from` to `to` is bounded.  An object is a clock
// (`[get_clocks a]`) or a register, named as in a PathCut.
struct BusSkew {
	std::vector<Object> from, to;
	int line = 0;
};

struct Sdc {
	std::string file;
	std::vector<CaseAnalysis> cases;
	std::vector<Clock> clocks;
	std::vector<ClockGroups> groups;
	std::vector<PathCut> cuts;
	std::vector<ClockCut> clock_cuts;
	std::vector<BusSkew> bus_skews;
	int skipped_commands = 0; // commands the checker has no use for
	std::vector<std::string> problems; // what could not be read, with its line
	bool loaded = false;
};

// Reads `path` into `sdc`.  Returns an empty string, or why the file could
// not be opened.  Commands that cannot be understood go to sdc.problems.
std::string load_sdc(const std::string &path, Sdc &sdc);

} // namespace checkrtl_sdc

#endif
