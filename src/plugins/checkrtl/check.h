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
#include <set>
#include <string>
#include <vector>

#include "clock_domains.h"
#include "comb_graph.h"
#include "conn_graph.h"
#include "liveness.h"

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
};

// What a check gets to look at.  All of it is read-only.
struct CheckContext {
	const DesignGraph &design;
	const DesignLiveness &liveness;
	// Built only when a rule that needs it is enabled; nullptr otherwise.
	const DesignCombGraph *comb;
	const DesignClocks *clocks;
	const std::set<std::string> &enabled; // rule ids to run
	const CheckOptions &options;
};

// One reported problem: bits [lo, hi] (RTLIL offsets) of one wire.
struct Finding {
	std::string rule;   // rule id: "undriven", "unused" ...
	std::string kind;   // finer class inside the rule, e.g. "unconnected"
	RTLIL::Module *module;
	RTLIL::Wire *wire;
	int lo, hi;
	std::string text;                // the sentence printed to the log
	std::vector<std::string> pins;   // the drivers / users named in it
	// Set when the finding stands for several element wires of one unpacked
	// array (`\mem[0]`, `\mem[1]` ...): the array name and how many
	// elements.  `wire`, `lo`, `hi` then describe the first of them.
	std::string array;
	int elements = 1;
	int bits = 0;                    // wire bits covered, over all elements
};

// Collects findings, prints them as warnings and counts them per rule.
class Reporter {
public:
	void report(Finding finding);

	int count(const std::string &rule) const;
	int total() const { return int(findings_.size()); }
	const std::vector<Finding> &findings() const { return findings_; }
	// Machine-readable copy of every finding, for scripts.
	void write_json(std::ostream &out, const DesignGraph &design) const;

private:
	std::vector<Finding> findings_;
	std::map<std::string, int> counts_;
};

// `\bus [7:4]` in HDL indices (honours start_offset and upto); just the name
// when the range is the whole of a single-bit wire.
std::string wire_range_str(const RTLIL::Wire *wire, int lo, int hi);

class Check {
public:
	struct Rule {
		std::string id;          // what the user enables and what findings are counted under
		std::string description; // one line, for `help checkrtl`
	};

	virtual ~Check() = default;
	virtual std::vector<Rule> rules() const = 0;
	// Run the enabled rules on one module.
	virtual void run(const CheckContext &context, const ModuleGraph &graph, Reporter &reporter) const = 0;
};

// Every check checkrtl knows, in the order they run.
std::vector<std::unique_ptr<Check>> all_checks();

// --- factories, one per file in checks/ ------------------------------------
std::unique_ptr<Check> make_connectivity_check(); // undriven, initonly, unused
std::unique_ptr<Check> make_comb_loop_check();    // combloop
std::unique_ptr<Check> make_multi_driver_check(); // multidriven
std::unique_ptr<Check> make_cdc_check();          // cdc

} // namespace checkrtl
YOSYS_NAMESPACE_END

#endif
