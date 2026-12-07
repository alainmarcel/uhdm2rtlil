// checkrtl: the interface every check implements, and how findings are reported.
//
// To add a check: implement Check in checks/<name>.cc, declare its factory at
// the bottom of this file, and add it to all_checks() in check.cc and to
// CHECKRTL_SOURCES in the top-level CMakeLists.txt.

#ifndef CHECKRTL_CHECK_H
#define CHECKRTL_CHECK_H

#include <map>
#include <ostream>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "clock_domains.h"
#include "comb_graph.h"
#include "conn_graph.h"
#include "liveness.h"
#include "loops.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

struct CheckOptions {
	// Report only wires with a public (user-visible, `\name`) name.
	bool public_only = false;
	// `unused` normally skips wires the designer did not write (names made
	// up by a frontend) and wires named `*unused*`.  This reports them too.
	bool report_all = false;
	// How many drivers / readers to name in one finding.
	int max_pins = 3;
	// How many violations of one rule the printed report lists.
	int max_listed = 100;
	// `depth`: the longest combinational path accepted, in levels.
	int max_depth = 40;
	// `testability`: how many signals to report per module and measure.
	int testability_points = 3;
	// `testability`: rank by SCOAP's counts instead of the entropy measure.
	bool testability_scoap = false;
};

// What a check gets to look at.  All of it is read-only.
struct CheckContext {
	const DesignGraph &design;
	const DesignLiveness &liveness;
	const DesignCombGraph *comb;
	const DesignLoops *loops;
	const DesignCdc *cdc; // nullptr until the clocks have been traced
	const std::set<std::string> &enabled; // rule ids to run
	const CheckOptions &options;
};

// One reported problem: bits [lo, hi] (RTLIL offsets) of one wire.
struct Finding {
	std::string rule;   // rule id: "undriven", "unused" ...
	std::string kind;   // finer class inside the rule, e.g. "unconnected"
	RTLIL::Module *module;
	RTLIL::Wire *wire; // nullptr for a finding on no signal: `array` then names its object
	int lo, hi;
	std::string text;                // the sentence printed to the log
	std::vector<std::string> pins;   // the drivers / users named in it
	// Set when the finding stands for several element wires of one unpacked
	// array (`\mem[0]`, `\mem[1]` ...): the array name and how many
	// elements.  `wire`, `lo`, `hi` then describe the first of them.
	std::string array;
	int elements = 1;
	int bits = 0;                    // wire bits covered, over all elements
	// For a finding about a path (cdc, rdc): where the launching register
	// or memory is declared.  `wire` is the capturing end.
	std::string source_src;
	// For a finding of a rule on the elaborated design, on a register: where
	// the register is written, the clocked block or the flip-flop cell.
	std::string register_src;
	// Set by the Reporter when a waiver covers the finding.
	bool waived = false;
	std::string waiver_reason;
};

// "This finding is known and accepted."  A finding is waived when every field
// that is given matches; `*` and `?` are wildcards.
struct Waiver {
	std::string rule = "*";   // rule id
	std::string kind = "*";   // kind inside the rule, e.g. "single_flop"
	std::string module = "*"; // module name, without the parameter suffix
	std::string signal = "*"; // wire name (the array name for a grouped finding)
	// For the findings that are about a path (cdc, rdc, reconv ...): where
	// it starts and where it is, rather than the wire it ends on.
	std::string source = "*";   // the launching register or memory, by design name (`u_a.q`, `memory u_f.storage`)
	std::string from = "*";     // the launching clock (or reset) domain; every one of them when there are several
	std::string to = "*";       // the capturing clock (or reset) domain
	std::string instance = "*"; // the instance the finding is in (the first, when it stands for several)
	std::string reason;       // why it is acceptable; required
	int used = 0;             // how many findings it covered
};

// Reads `[{...}, ...]` or `{"waivers": [{...}, ...]}`.  Returns an error
// message, empty on success.
std::string load_waivers(const std::string &filename, std::vector<Waiver> &waivers);

// Collects findings, prints them as warnings and counts them per rule.
class DesignCdc;

class Reporter {
public:
	// Findings covered by one of these are recorded as waived: they are not
	// printed as warnings and do not count.  A wire can also waive itself
	// with the attribute (* checkrtl_waive *) (every rule) or
	// (* checkrtl_waive = "cdc unused" *) (the rules listed).
	void set_waivers(std::vector<Waiver> waivers) { waivers_ = std::move(waivers); }
	const std::vector<Waiver> &waivers() const { return waivers_; }
	// The attribute that marks a register as an intended clock crossing
	// (-cdc-attr; empty: none).
	void set_cdc_attr(const std::string &name) { cdc_attr_ = name; }

	// For a command built on the checker with rules of its own: the name in
	// the first and last line of the report (default `checkrtl`), and the
	// severity of a rule the table of rule_severity() does not know.
	void set_tool(const std::string &name) { tool_ = name; }
	void set_severity(const std::string &rule, const std::string &severity) { severities_[rule] = severity; }
	std::string severity(const std::string &rule) const;

	void report(Finding finding);

	// Findings that are not waived.
	int count(const std::string &rule) const;
	int waived(const std::string &rule) const;
	int total() const { return total_; }
	const std::vector<Finding> &findings() const { return findings_; }
	// The report a person reads: the clocks and resets of the design, then
	// every violation, grouped by rule and in a fixed order, then a table of
	// the counts.  `rules` maps the id of each rule that ran to its one-line
	// description.  The text between the first and the last line is stable
	// from run to run, so a test can keep it as its expected result.
	// At most `max_listed` violations of each rule are listed (0: all); the
	// counts are always complete, and so is the JSON file.
	void print(const std::map<std::string, std::string> &rules, const DesignCdc *cdc, int max_listed) const;
	// The same content for scripts: the rules that ran, the clocks and
	// resets, every violation with the attributes of its wire, the counts.
	void write_json(std::ostream &out, const DesignGraph &design, const std::map<std::string, std::string> &rules,
			const DesignCdc *cdc) const;

private:
	std::mutex mutex_; // report() is called from the threads of the module checks
	std::vector<Finding> findings_;
	std::vector<Waiver> waivers_;
	std::string cdc_attr_ = "ASYNC_REG";
	std::string tool_ = "checkrtl";
	std::map<std::string, std::string> severities_;
	std::map<std::string, int> counts_, waived_;
	int total_ = 0;
};

// How serious a finding of a rule is, for a tool that sorts or filters them:
// "error" (the design does not do what is written, or simulation and the
// gates can disagree), "warning" (a likely mistake, or a risk), "info" (a
// measure).  A rule the table does not know is a "warning".
const char *rule_severity(const std::string &rule);

// A module name a person can read: `$paramod\fifo\W=s32'0000...1000\D=...`
// becomes `fifo#(W=8,D=16)`, and `$paramod$<hash>\fifo` becomes
// `fifo#(<first 8 digits of the hash>)`.
std::string readable_module_name(const RTLIL::Module *module);

// `\bus [7:4]` in HDL indices (honours start_offset and upto); just the name
// when the range is the whole of a single-bit wire.
std::string wire_range_str(const RTLIL::Wire *wire, int lo, int hi);

// Unpacked arrays are one wire per element in RTLIL (`\mem[0]`, `\mem[1]` ...).
// Replaces the findings that cover whole element wires of one array, with
// the same kind and text, by one finding for the array.
std::vector<Finding> group_array_findings(const ModuleGraph &graph, std::vector<Finding> findings);

class Check {
public:
	struct Rule {
		std::string id;          // what the user enables and what findings are counted under
		std::string description; // one line, for `help checkrtl`
	};

	virtual ~Check() = default;
	virtual std::vector<Rule> rules() const = 0;
	// When the check reports: 2 with the loop analysis, 4 with all the
	// others (see the phases in checkrtl.cc).
	virtual int phase() const { return 4; }
	// Run the enabled rules on one module.
	virtual void run(const CheckContext &context, const ModuleGraph &graph, Reporter &reporter) const = 0;
};

// The entropy measure of rule `testability`, averaged over the signals the
// designer wrote in a module (checks/testability.cc).  Constants and signals
// nothing observes are left out, as in the rule.
struct ModuleTestability {
	double controllability = 1.0; // mean over the bits that are not inputs
	double observability = 1.0;   // mean over the bits that are not outputs
	size_t bits = 0;              // bits measured
};
ModuleTestability module_testability(const ModuleGraph &graph);

// Every check checkrtl knows, in the order they run.
std::vector<std::unique_ptr<Check>> all_checks();

// --- factories, one per file in checks/ ------------------------------------
std::unique_ptr<Check> make_connectivity_check(); // undriven, initonly, unused
std::unique_ptr<Check> make_comb_loop_check();    // combloop
std::unique_ptr<Check> make_multi_driver_check(); // multidriven
std::unique_ptr<Check> make_latch_check();        // latch
std::unique_ptr<Check> make_xsource_check();      // xsource
std::unique_ptr<Check> make_stuck_check();        // stuck
std::unique_ptr<Check> make_portwidth_check();    // portwidth
std::unique_ptr<Check> make_tristate_check();     // tristate
std::unique_ptr<Check> make_fsm_check();          // fsm
std::unique_ptr<Check> make_casepragma_check();   // casepragma
std::unique_ptr<Check> make_dead_check();         // dead
std::unique_ptr<Check> make_testability_check();  // testability

// The rules that work on the elaborated design (checks/design_rules.cc).
std::vector<std::unique_ptr<Check>> make_design_rule_checks();

} // namespace checkrtl
YOSYS_NAMESPACE_END

#endif
