// checkrtl: immutable connectivity graph over RTLIL.
//
// RTLIL has no connectivity representation of its own: a wire does not know
// who drives it or who reads it.  That information is spread over cell port
// connections, module-level `connect` statements and processes.  ModuleGraph
// collects it once, at wire-BIT granularity, into two compressed adjacency
// arrays (drivers per bit, readers per bit).
//
// Both the RTLIL and the graph are treated as immutable: the graph is built in
// one pass and never updated, so it can use flat arrays with no per-bit
// allocation, and every check can share one instance.  Nothing here modifies
// the design.
//
// Three properties matter to the checks built on top:
//
//  * `connect a b` between two wires is an ALIAS: both names are the same net.
//    Frontends emit it in either direction (uhdm2rtlil writes
//    `connect \arr[3] \arr [15:12]` whether the element or the flat array is
//    the side that gets written), so the direction of a connect says nothing
//    about who drives whom.  The graph keeps the alias edges and groups bits
//    into nets; a check finds the driven end by looking for the real drivers.
//    A `connect` from a constant is a real driver.
//  * Processes are first-class.  checkrtl runs between `hierarchy` and `proc`,
//    so most drivers still live in RTLIL::Process bodies.
//  * Slices are kept exact.  A pin records which bit of which port / signal it
//    is, so a check can report `\bus [7:4]` rather than the whole wire.

#ifndef CHECKRTL_CONN_GRAPH_H
#define CHECKRTL_CONN_GRAPH_H

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "kernel/yosys.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

// Dense index of one wire bit inside one module: wire base + RTLIL bit offset.
using BitId = uint32_t;
// Index into ModuleGraph::nodes().
using NodeId = uint32_t;
// Dense index of one net: a set of bits joined by wire-to-wire `connect`s.
using NetId = uint32_t;

// What a node of the graph is.  A node is anything that drives or reads bits.
enum class NodeKind : uint8_t {
	ModulePort, // the outside world, seen through one port wire of the module
	Cell,       // a cell (operator, flip-flop, memory port, module instance ...)
	Connect,    // one module-level `connect lhs rhs`
	Process,    // one RTLIL::Process
};

// How a pin touches the bit it is attached to.
enum class PinRole : uint8_t {
	// drivers
	PortInput,     // module input port: driven from outside the module
	CellOutput,    // cell output port
	CellUnknown,   // port of a cell whose type has no known direction (driver AND reader)
	CellInout,     // inout port of a cell (driver AND reader)
	ConnectConst,  // `connect` of a constant to this bit
	ProcAssignLhs, // target of an assignment in a process (case action or sync update)
	// readers
	PortOutput,    // module output port: read from outside the module
	CellInput,     // cell input port
	ProcAssignRhs, // value of an assignment in a process
	ProcSwitch,    // signal a `switch` selects on
	ProcCompare,   // value a `case` compares against
	ProcSync,      // signal a sync rule triggers on (clock, async reset ...)
	ProcMemWrite,  // address / data / enable of a memory write action
};

const char *pin_role_name(PinRole role);

// The number of threads the per-module work may use (`checkrtl -mt <n>`);
// 1 runs everything on the calling thread.
int thread_count();
void set_thread_count(int threads);

// fn(i) for every i in [0, n), on thread_count() threads.  The calls must
// not depend on each other, must not log, and must only write to what
// belongs to their own i.
template <typename Fn> void parallel_for(size_t n, Fn fn)
{
	size_t threads = std::min(size_t(thread_count()), n);
	if (threads <= 1) {
		for (size_t i = 0; i < n; i++)
			fn(i);
		return;
	}
	std::atomic<size_t> next{0};
	auto worker = [&]() {
		for (size_t i = next.fetch_add(1); i < n; i = next.fetch_add(1))
			fn(i);
	};
	std::vector<std::thread> pool;
	for (size_t t = 1; t < threads; t++)
		pool.emplace_back(worker);
	worker();
	for (auto &thread : pool)
		thread.join();
}

// log_signal() as a string, callable from several threads (log_signal
// itself formats into a buffer the whole process shares).
std::string sig_str(const RTLIL::SigSpec &sig);

// Where the time and the memory of a run go: one line per step, printed
// after the report.  lap() closes the step that started at the previous
// lap() (or at start()); steps of the same name add up.
class Profile {
public:
	static Profile &get();
	void start();
	void lap(const std::string &step);
	void print() const;

private:
	struct Step {
		std::string name;
		double seconds = 0;
		long grown_kb = 0; // resident memory, after minus before
	};
	std::vector<Step> steps_;
	double t0_ = 0, last_ = 0;
	long last_rss_ = 0;
};

// `$paramod\fifo\W=s32'...` as `fifo#(W=8)`: a module or cell type the way
// the designer wrote it.  Any other name is returned unchanged.
std::string readable_type_name(const std::string &name);

struct Node {
	NodeKind kind;
	union {
		RTLIL::Wire *port;       // ModulePort
		RTLIL::Cell *cell;       // Cell
		int connect_index;       // Connect: index into module->connections()
		RTLIL::Process *process; // Process
	};
};

// One attachment of a node to a wire bit.
struct Pin {
	NodeId node;
	PinRole role;
	RTLIL::IdString port; // cell port name; empty for every other node kind
	int offset;           // bit index inside the port / signal the pin belongs to
};

// A wire-to-wire `connect` seen from one of its two bits.
struct AliasEdge {
	BitId other;
	// True when `other` is on the right-hand side of the connect, i.e. the
	// side a frontend conventionally means as the source.  Only a hint.
	bool other_is_rhs;
};

// Contiguous, read-only view of an array.
template <typename T> struct Range {
	const T *first = nullptr;
	const T *last = nullptr;
	const T *begin() const { return first; }
	const T *end() const { return last; }
	size_t size() const { return last - first; }
	bool empty() const { return first == last; }
	const T &operator[](size_t i) const { return first[i]; }
};

using PinRange = Range<Pin>;

class ModuleGraph {
public:
	// Builds the graph.  `module` is only read.
	explicit ModuleGraph(RTLIL::Module *module);

	ModuleGraph(const ModuleGraph &) = delete;
	ModuleGraph &operator=(const ModuleGraph &) = delete;

	RTLIL::Module *module() const { return module_; }

	// --- bits -------------------------------------------------------------
	size_t num_bits() const { return bit_wire_.size(); }
	// Wires in a stable order (module port wires first, then by name).
	const std::vector<RTLIL::Wire *> &wires() const { return wires_; }
	// BitId of bit 0 of `wire`; its bits are base .. base + width - 1.
	BitId wire_base(const RTLIL::Wire *wire) const { return wire_base_.at(wire); }
	BitId bit_id(const RTLIL::SigBit &bit) const { return wire_base(bit.wire) + bit.offset; }
	RTLIL::SigBit sigbit(BitId id) const;

	// --- connectivity -----------------------------------------------------
	// Pins attached to this bit under this name.  Aliases of the bit (other
	// names of the same net) have their own pins: see net_bits().
	PinRange drivers(BitId id) const { return range(driver_start_, driver_pins_, id); }
	PinRange readers(BitId id) const { return range(reader_start_, reader_pins_, id); }
	bool is_driven(BitId id) const { return driver_start_[id] != driver_start_[id + 1]; }
	bool is_read(BitId id) const { return reader_start_[id] != reader_start_[id + 1]; }

	// --- nets -------------------------------------------------------------
	// Wire-to-wire connects touching this bit.
	Range<AliasEdge> aliases(BitId id) const
	{
		return Range<AliasEdge>{alias_edges_.data() + alias_start_[id], alias_edges_.data() + alias_start_[id + 1]};
	}
	size_t num_nets() const { return net_start_.size() - 1; }
	NetId net(BitId id) const { return bit_net_[id]; }
	// Every name of the net, in increasing BitId order.
	Range<BitId> net_bits(NetId id) const
	{
		return Range<BitId>{net_members_.data() + net_start_[id], net_members_.data() + net_start_[id + 1]};
	}

	// --- value copies inside processes --------------------------------------
	// Bits whose value a process copies into this one unchanged
	// (`assign $0\q \d`, `update \q $0\q`).  A copy is directed.
	Range<BitId> copy_sources(BitId id) const
	{
		return Range<BitId>{copy_srcs_.data() + copy_start_[id], copy_srcs_.data() + copy_start_[id + 1]};
	}
	// The bit has a defined power-up value: an `init` attribute bit that is
	// 0 or 1, or an assignment in an `initial` block (a `sync init` rule).
	// That is a value, not a driver, so it is kept apart from drivers().
	bool has_init(BitId id) const { return has_init_[id]; }

	// --- nodes ------------------------------------------------------------
	const std::vector<Node> &nodes() const { return nodes_; }
	const Node &node(NodeId id) const { return nodes_[id]; }
	// "port A[3] of cell $add$x ($add)", "connect #4", "process $proc$y" ...
	std::string describe(const Pin &pin) const;

	// Number of pins on cells whose port direction could not be determined.
	size_t num_unknown_direction_pins() const { return unknown_direction_pins_; }

private:
	struct Builder;

	static PinRange range(const std::vector<uint32_t> &start, const std::vector<Pin> &pins, BitId id) {
		return PinRange{pins.data() + start[id], pins.data() + start[id + 1]};
	}

	RTLIL::Module *module_;
	std::vector<RTLIL::Wire *> wires_;
	std::unordered_map<const RTLIL::Wire *, BitId> wire_base_;
	std::vector<uint32_t> bit_wire_; // BitId -> index into wires_
	std::vector<Node> nodes_;
	// Compressed adjacency: pins of bit i are [start[i], start[i + 1]).
	std::vector<uint32_t> driver_start_, reader_start_;
	std::vector<Pin> driver_pins_, reader_pins_;
	std::vector<bool> has_init_;
	std::vector<uint32_t> alias_start_;
	std::vector<AliasEdge> alias_edges_;
	std::vector<NetId> bit_net_;
	std::vector<uint32_t> net_start_;
	std::vector<BitId> net_members_;
	std::vector<uint32_t> copy_start_;
	std::vector<BitId> copy_srcs_;
	size_t unknown_direction_pins_ = 0;
};

// One ModuleGraph per module, plus where each module is instantiated.  The
// instance table is what later cross-hierarchy checks will walk.
class DesignConstants;

class DesignGraph {
public:
	struct Instance {
		RTLIL::Module *parent;
		RTLIL::Cell *cell;
	};

	DesignGraph(RTLIL::Design *design, const std::vector<RTLIL::Module *> &modules);

	RTLIL::Design *design() const { return design_; }
	// Signals held at a constant (`set_case_analysis`), or nullptr: see
	// constants.h.  Set before the combinational graph is built.
	const DesignConstants *constants() const { return constants_; }
	void set_constants(const DesignConstants *constants) { constants_ = constants; }
	const std::vector<std::unique_ptr<ModuleGraph>> &modules() const { return graphs_; }
	// nullptr when `module` was not part of the set the graph was built for.
	const ModuleGraph *graph(const RTLIL::Module *module) const;
	// Every module, each one after all the modules it instantiates.
	std::vector<const ModuleGraph *> bottom_up() const;
	// Cells (in the built modules) that instantiate `module`.
	const std::vector<Instance> &instances_of(const RTLIL::Module *module) const;

private:
	RTLIL::Design *design_;
	const DesignConstants *constants_ = nullptr;
	std::vector<std::unique_ptr<ModuleGraph>> graphs_;
	std::unordered_map<const RTLIL::Module *, const ModuleGraph *> by_module_;
	std::unordered_map<const RTLIL::Module *, std::vector<Instance>> instances_;
	std::vector<Instance> no_instances_;
};

} // namespace checkrtl
YOSYS_NAMESPACE_END

#endif
