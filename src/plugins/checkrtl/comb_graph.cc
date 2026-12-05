// checkrtl: construction of the combinational dependency graph.  See
// comb_graph.h.

#include "comb_graph.h"
#include "constants.h"

#include <algorithm>
#include <iterator>
#include <map>
#include <set>
#include <unordered_map>

#include "kernel/celledges.h"
#include "kernel/celltypes.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

namespace {

// Follow a 1-bit condition back through the cells a frontend puts between a
// reset pin and the `switch` that tests it (`!rst_n`, `rst == 1'b1`).  Returns
// the index in `targets` of the net the condition is a function of, or -1.
int condition_source(const ModuleGraph &g, RTLIL::SigBit bit, const std::vector<NetId> &targets)
{
	for (int hops = 0; hops < 4; hops++) {
		if (bit.wire == nullptr)
			return -1;
		NetId net = g.net(g.bit_id(bit));
		for (size_t i = 0; i < targets.size(); i++)
			if (targets[i] == net)
				return int(i);
		RTLIL::Cell *driver = nullptr;
		for (BitId name : g.net_bits(net))
			for (auto &pin : g.drivers(name))
				if (pin.role == PinRole::CellOutput)
					driver = g.node(pin.node).cell;
		if (driver == nullptr)
			return -1;
		RTLIL::SigSpec next;
		if (driver->type.in(ID($not), ID($logic_not), ID($reduce_bool), ID($reduce_or), ID($reduce_and), ID($pos)))
			next = driver->getPort(ID::A);
		else if (driver->type.in(ID($eq), ID($ne), ID($eqx), ID($nex)))
			next = driver->getPort(ID::A).is_fully_const() ? driver->getPort(ID::B) : driver->getPort(ID::A);
		if (next.size() != 1)
			return -1;
		bit = next[0];
	}
	return -1;
}

} // namespace

// A process with several edge-triggered rules is a flip-flop with asynchronous
// controls: `always_ff @(posedge clk or negedge rst_n)`.  One of the edges is
// the clock; the others act immediately.  The asynchronous ones are recognised
// the way `proc_arst` does it: the body tests them first, in nested `if`s.
// The clock is the edge that is left, when exactly one is.
ProcessTiming process_timing(const ModuleGraph &g, const RTLIL::Process *proc)
{
	ProcessTiming timing;
	std::vector<RTLIL::SigBit> edges;
	std::vector<bool> rising;
	std::vector<NetId> nets;
	for (auto sync : proc->syncs) {
		if (sync->type != RTLIL::SyncType::STp && sync->type != RTLIL::SyncType::STn && sync->type != RTLIL::SyncType::STe)
			continue;
		timing.clocked = true;
		if (sync->signal.size() == 1 && sync->signal[0].wire != nullptr) {
			edges.push_back(sync->signal[0]);
			rising.push_back(sync->type != RTLIL::SyncType::STn);
			nets.push_back(g.net(g.bit_id(sync->signal[0])));
		}
	}
	std::vector<bool> is_async(edges.size(), false);
	const RTLIL::CaseRule *body = &proc->root_case;
	for (size_t found = 0; found + 1 < edges.size() && !body->switches.empty(); found++) {
		const RTLIL::SwitchRule *sw = body->switches[0];
		if (sw->signal.size() != 1 || sw->cases.empty())
			break;
		int which = condition_source(g, sw->signal[0], nets);
		if (which < 0 || is_async[which])
			break;
		is_async[which] = true;
		timing.async_controls.push_back(edges[which]);
		timing.async_active_high.push_back(rising[which]);
		body = sw->cases.back(); // the branch where this control is inactive
	}
	timing.clocked_body = body;
	int clocks = 0;
	for (size_t i = 0; i < edges.size(); i++)
		if (!is_async[i]) {
			timing.clock = edges[i];
			clocks++;
		}
	timing.clock_known = clocks == 1;
	return timing;
}

struct CombGraph::Builder {
	CombGraph &cg;
	const ModuleGraph &g;
	struct Edge {
		CombNode from, to;
		bool copy;
		bool latched = false;
		bool async = false;
	};
	std::vector<Edge> edges;
	// Latch bits found while walking the processes, and the plain updates
	// (`update \q $0\q`) that carry a latched temporary to its variable.
	std::vector<std::pair<CombNode, RTLIL::Process *>> latches;
	std::vector<std::pair<CombNode, int>> x_sources;
	struct LatchCopy {
		CombNode from, to;
		RTLIL::Process *process;
	};
	std::vector<LatchCopy> latch_copies;
	std::map<CombNode, CombNode> only_holds; // a staged value that is only the copy of its variable -> the variable

	Builder(CombGraph &cg) : cg(cg), g(cg.graph_) {}

	static constexpr CombNode none = CombNode(-1);

	CombNode net_of(const RTLIL::SigBit &bit) const { return bit.wire ? CombNode(g.net(g.bit_id(bit))) : none; }

	// Case-analysis constants of this module (constants.h), or nullptr.
	const std::vector<uint8_t> *kconst = nullptr;
	bool is_kconst(CombNode node) const { return kconst != nullptr && node < kconst->size() && (*kconst)[node] != DesignConstants::kUnknown; }

	void edge(CombNode from, CombNode to, bool copy = false, bool latched = false, bool async = false)
	{
		// A constant depends on nothing, and nothing depends on it.
		if (kconst != nullptr && (is_kconst(from) || is_kconst(to)))
			return;
		if (from != none && to != none)
			edges.push_back({from, to, copy, latched, async});
	}

	CombNode helper(RTLIL::Cell *cell, RTLIL::Process *process)
	{
		cg.helpers_.push_back({cell, process});
		return CombNode(g.num_nets() + cg.helpers_.size() - 1);
	}

	// ----------------------------------------------------------------- cells
	struct EdgesDb : AbstractCellEdgesDatabase {
		Builder &b;
		explicit EdgesDb(Builder &b) : b(b) {}
		void add_edge(RTLIL::Cell *cell, RTLIL::IdString from_port, int from_bit, RTLIL::IdString to_port, int to_bit, int) override
		{
			const RTLIL::SigSpec &from = cell->getPort(from_port), &to = cell->getPort(to_port);
			// Into the output of a flip-flop cell: an asynchronous control.
			// (A latch cell is transparent: its data does get through.)
			bool async = cell->is_builtin_ff() && !cell->type.in(ID($dlatch), ID($adlatch), ID($dlatchsr)) &&
				     !cell->type.begins_with("$_DLATCH");
			if (from_bit < from.size() && to_bit < to.size())
				b.edge(b.net_of(from[from_bit]), b.net_of(to[to_bit]), false, false, async);
		}
	};

	// The value of a bit when it is a constant: a literal, or a wire whose
	// net has exactly one driver and that driver is a `connect` of a constant
	// (`assign idx = 2;`).  Returns Sm ("marker") when the value is unknown.
	RTLIL::State const_value(const RTLIL::SigBit &bit) const
	{
		if (bit.wire == nullptr)
			return bit.data;
		if (is_kconst(net_of(bit)))
			return (*kconst)[net_of(bit)] ? RTLIL::State::S1 : RTLIL::State::S0;
		RTLIL::State value = RTLIL::State::Sm;
		int drivers = 0;
		for (BitId name : g.net_bits(g.net(g.bit_id(bit))))
			for (auto &pin : g.drivers(name)) {
				drivers++;
				if (pin.role == PinRole::ConnectConst) {
					auto &conn = g.module()->connections()[g.node(pin.node).connect_index];
					value = conn.second[pin.offset].data;
				}
			}
		return drivers == 1 ? value : RTLIL::State::Sm;
	}

	// The integer a signal holds when every bit is a known 0 or 1.
	bool const_int(const RTLIL::SigSpec &sig, bool is_signed, long long &value) const
	{
		value = 0;
		for (int i = 0; i < sig.size(); i++) {
			RTLIL::State bit = const_value(sig[i]);
			if (bit != RTLIL::State::S0 && bit != RTLIL::State::S1)
				return false;
			if (bit == RTLIL::State::S1) {
				if (i >= 40)
					return false; // an absurd amount: leave it to the general case
				value |= 1LL << i;
			}
		}
		if (is_signed && sig.size() > 0 && sig.size() <= 40 && (value >> (sig.size() - 1)) & 1)
			value -= 1LL << sig.size();
		return true;
	}

	// A selector whose select input is a constant picks fixed bits of its
	// data input: bit i of the output depends on one input bit, not on all
	// of them.  Without this, `x[r][i] = x[r-1][P[r][i]]` with a constant
	// table `P` reads as "every bit of x depends on every bit of x".
	// Returns false when the cell is not such a selector.
	bool add_constant_selector(RTLIL::Cell *cell)
	{
		if (cell->type == ID($mux)) {
			RTLIL::State sel = const_value(cell->getPort(ID::S)[0]);
			if (sel != RTLIL::State::S0 && sel != RTLIL::State::S1)
				return false;
			const RTLIL::SigSpec &data = cell->getPort(sel == RTLIL::State::S1 ? ID::B : ID::A), &y = cell->getPort(ID::Y);
			// The output is the selected input, bit for bit: a plain copy.
			for (int i = 0; i < y.size() && i < data.size(); i++)
				edge(net_of(data[i]), net_of(y[i]), true);
			return true;
		}
		bool right = cell->type.in(ID($shr), ID($sshr), ID($shift), ID($shiftx));
		if (!right && !cell->type.in(ID($shl), ID($sshl)))
			return false;
		bool b_signed = cell->type.in(ID($shift), ID($shiftx)) && cell->getParam(ID::B_SIGNED).as_bool();
		long long amount;
		if (!const_int(cell->getPort(ID::B), b_signed, amount))
			return false;
		if (!right)
			amount = -amount;
		const RTLIL::SigSpec &a = cell->getPort(ID::A), &y = cell->getPort(ID::Y);
		// Bits shifted in from beyond the top are copies of the sign bit for
		// an arithmetic shift of a signed operand, constants otherwise.
		bool sign_fill = cell->type.in(ID($sshr), ID($shift)) && cell->getParam(ID::A_SIGNED).as_bool() && a.size() > 0;
		for (int i = 0; i < y.size(); i++) {
			long long src = i + amount;
			if (src >= 0 && src < a.size())
				edge(net_of(a[int(src)]), net_of(y[i]));
			else if (src >= a.size() && sign_fill)
				edge(net_of(a[a.size() - 1]), net_of(y[i]));
		}
		return true;
	}

	// Cells whose per-bit arcs grow with the product of their port widths:
	// past a size, one helper node between inputs and outputs is used.
	static bool costly(RTLIL::Cell *cell)
	{
		if (!cell->type.in(ID($add), ID($sub), ID($shl), ID($shr), ID($sshl), ID($sshr), ID($shift), ID($shiftx), ID($pmux), ID($bmux)))
			return false;
		int in = 0, out = 0;
		for (auto &conn : cell->connections()) {
			if (cell->input(conn.first))
				in += conn.second.size();
			if (cell->output(conn.first))
				out += conn.second.size();
		}
		return in + out >= 1024 || in * out >= 1024;
	}

	void all_inputs_to_all_outputs(RTLIL::Cell *cell)
	{
		CombNode h = helper(cell, nullptr);
		for (auto &conn : cell->connections()) {
			if (cell->input(conn.first))
				for (auto bit : conn.second)
					edge(net_of(bit), h);
			if (cell->output(conn.first))
				for (auto bit : conn.second)
					edge(h, net_of(bit));
		}
	}

	void add_instance(RTLIL::Cell *cell, const CombGraph &child)
	{
		const ModuleGraph &cgraph = child.graph();
		for (auto &conn : cell->connections()) {
			RTLIL::Wire *port = cgraph.module()->wire(conn.first);
			if (port == nullptr || !port->port_output)
				continue;
			BitId base = cgraph.wire_base(port);
			for (int i = 0; i < conn.second.size() && i < port->width; i++) {
				CombNode to = net_of(conn.second[i]);
				if (to == none)
					continue;
				BitId copy_of = child.output_copy_of(base + i);
				child.for_each_output_dep(base + i, [&](BitId in, bool latched, bool async) {
					RTLIL::SigBit child_in = cgraph.sigbit(in);
					if (!cell->hasPort(child_in.wire->name))
						return;
					const RTLIL::SigSpec &actual = cell->getPort(child_in.wire->name);
					if (child_in.offset < actual.size())
						edge(net_of(actual[child_in.offset]), to, in == copy_of, latched, async);
				});
			}
		}
	}

	void add_cells(const DesignGraph &design, const DesignCombGraph &children)
	{
		EdgesDb db(*this);
		for (auto cell : g.module()->cells()) {
			if (RTLIL::Module *type = design.design()->module(cell->type)) {
				if (const CombGraph *child = children.of(design.graph(type)))
					add_instance(cell, *child);
				continue;
			}
			bool timed = yosys_celltypes.cell_evaluable(cell->type) || cell->is_builtin_ff() ||
				     cell->type.in(ID($mem_v2), ID($memrd), ID($memrd_v2), ID($barrier));
			if (!timed)
				continue;
			if (add_constant_selector(cell))
				continue;
			if (cell->type == ID($mux)) {
				const RTLIL::SigSpec &a = cell->getPort(ID::A), &b = cell->getPort(ID::B), &y = cell->getPort(ID::Y);
				CombNode sel = net_of(cell->getPort(ID::S)[0]);
				for (int i = 0; i < y.size() && i < a.size() && i < b.size(); i++)
					muxes.push_back({net_of(y[i]), net_of(a[i]), net_of(b[i]), sel});
			}
			if (costly(cell) || !db.add_edges_from_cell(cell))
				all_inputs_to_all_outputs(cell);
		}
	}

	// ------------------------------------------------------------- processes
	// What reaches one assigned bit at the end of a case body.
	struct Reach {
		// (source node, is a plain copy)
		std::vector<std::pair<CombNode, bool>> deps;
		bool always = false; // assigned on every path through the body
		bool x = false;      // one of the assignments that reach the end gives it `x`
	};
	using ReachMap = std::map<BitId, Reach>;

	static void merge(std::vector<std::pair<CombNode, bool>> &into, const std::vector<std::pair<CombNode, bool>> &from)
	{
		into.insert(into.end(), from.begin(), from.end());
	}

	// `scope` is the helper node that carries every condition guarding this
	// case body (none at the root).
	ReachMap reach(const RTLIL::CaseRule &rule, CombNode scope, RTLIL::Process *process)
	{
		ReachMap cur;
		for (auto &action : rule.actions) {
			int width = std::min(action.first.size(), action.second.size());
			for (int k = 0; k < width; k++) {
				RTLIL::SigBit l = action.first[k];
				if (l.wire == nullptr)
					continue;
				Reach r;
				r.always = true;
				if (scope != none)
					r.deps.push_back({scope, false});
				CombNode src = net_of(action.second[k]);
				if (src != none)
					r.deps.push_back({src, true});
				else
					r.x = action.second[k].data == RTLIL::State::Sx;
				cur[g.bit_id(l)] = std::move(r); // a later assignment overwrites
			}
		}
		for (auto sw : rule.switches) {
			// The items can cover every value of the selector (a `case` on
			// 3 bits with its 8 items): a default after them is never
			// taken.  Or the designer can say they cover everything
			// (`unique case`, `full_case`).
			// An item with don't-care bits (`casez`: `4'b1???`) covers
			// every value those bits can take.
			// The constant bits of the selector do not count: `case (r)` with
			// unsized items compares { 62'0, r } with 64-bit constants.  An
			// item that disagrees with one of them is never taken.
			bool enumerated = false;
			std::vector<int> free_bits;
			for (int b = 0; b < sw->signal.size(); b++)
				if (sw->signal[b].wire != nullptr)
					free_bits.push_back(b);
			if (!free_bits.empty() && free_bits.size() <= 16) {
				int width = int(free_bits.size());
				std::vector<bool> covered(size_t(1) << width, false);
				size_t n_covered = 0;
				for (auto sub : sw->cases)
					for (auto &compare : sub->compare) {
						if (!compare.is_fully_const() || compare.size() != sw->signal.size())
							continue;
						bool possible = true;
						for (int b = 0; b < compare.size() && possible; b++) {
							RTLIL::State bit = compare[b].data, held = sw->signal[b].data;
							if (sw->signal[b].wire == nullptr && (bit == RTLIL::State::S0 || bit == RTLIL::State::S1) && bit != held)
								possible = false;
						}
						if (!possible)
							continue;
						uint32_t fixed = 0, free_mask = 0;
						for (int b = 0; b < width; b++) {
							RTLIL::State bit = compare[free_bits[b]].data;
							if (bit == RTLIL::State::S1)
								fixed |= 1u << b;
							else if (bit != RTLIL::State::S0)
								free_mask |= 1u << b;
						}
						// every subset of the free bits
						for (uint32_t sub_mask = free_mask;; sub_mask = (sub_mask - 1) & free_mask) {
							if (!covered[fixed | sub_mask]) {
								covered[fixed | sub_mask] = true;
								n_covered++;
							}
							if (sub_mask == 0)
								break;
						}
					}
				enumerated = n_covered == covered.size();
			}
			bool full = enumerated || sw->get_bool_attribute(ID::full_case);
			std::vector<ReachMap> branches;
			bool has_default = false;
			// A selector held at a constant (case analysis) takes one item.
			std::vector<RTLIL::State> selector_bits;
			bool selector_known = kconst != nullptr && sw->signal.size() > 0;
			for (auto bit : sw->signal) {
				RTLIL::State v = selector_known ? const_value(bit) : RTLIL::State::Sm;
				selector_known = selector_known && (v == RTLIL::State::S0 || v == RTLIL::State::S1);
				selector_bits.push_back(v);
			}
			RTLIL::Const selector(selector_bits);
			for (auto sub : sw->cases) {
				if (has_default)
					break; // unreachable after a default
				if (enumerated && sub->compare.empty())
					break; // unreachable: every value has its item
				if (selector_known && !sub->compare.empty()) {
					bool comparable = true, taken = false;
					for (auto &compare : sub->compare) {
						comparable = comparable && compare.is_fully_def();
						taken = taken || (compare.is_fully_def() && compare.as_const() == selector);
					}
					if (comparable && !taken)
						continue; // never taken in this mode
					if (taken) {
						// ... and nothing after it is
						CombNode taken_scope = helper(nullptr, process);
						edge(scope, taken_scope);
						has_default = true;
						branches.push_back(reach(*sub, taken_scope, process));
						continue;
					}
				}
				CombNode sub_scope = helper(nullptr, process);
				edge(scope, sub_scope);
				for (auto bit : sw->signal)
					edge(net_of(bit), sub_scope);
				for (auto &compare : sub->compare)
					for (auto bit : compare)
						edge(net_of(bit), sub_scope);
				has_default = sub->compare.empty();
				branches.push_back(reach(*sub, sub_scope, process));
			}
			std::map<BitId, int> assigned_in;
			for (auto &branch : branches)
				for (auto &it : branch)
					assigned_in[it.first] += it.second.always ? 1 : 0;
			ReachMap merged;
			for (auto &branch : branches)
				for (auto &it : branch) {
					merge(merged[it.first].deps, it.second.deps);
					merged[it.first].x = merged[it.first].x || it.second.x;
				}
			for (auto &it : merged) {
				bool every_path = (has_default || full) && assigned_in[it.first] == int(branches.size());
				Reach &dst = cur[it.first];
				if (every_path) {
					dst.deps = std::move(it.second.deps);
					dst.always = true;
					dst.x = it.second.x;
				} else {
					merge(dst.deps, it.second.deps);
					dst.x = dst.x || it.second.x;
				}
			}
		}
		return cur;
	}

	// The outputs of a flip-flop depend on its asynchronous controls with no
	// clock edge in between.
	void add_async_controls(RTLIL::Process *proc)
	{
		ProcessTiming timing = process_timing(g, proc);
		if (timing.async_controls.empty())
			return;
		for (auto sync : proc->syncs) {
			if (sync->type != RTLIL::SyncType::STp && sync->type != RTLIL::SyncType::STn && sync->type != RTLIL::SyncType::STe)
				continue;
			for (auto &action : sync->actions)
				for (auto bit : action.first)
					for (auto &control : timing.async_controls)
						edge(net_of(control), net_of(bit), false, false, true);
		}
	}

	void add_processes()
	{
		for (auto &it : g.module()->processes) {
			RTLIL::Process *proc = it.second;
			bool is_init = false;
			for (auto sync : proc->syncs)
				is_init = is_init || sync->type == RTLIL::SyncType::STi;
			if (is_init)
				continue;
			bool clocked = false;
			for (auto sync : proc->syncs)
				clocked = clocked || sync->type == RTLIL::SyncType::STp || sync->type == RTLIL::SyncType::STn ||
					  sync->type == RTLIL::SyncType::STe;
			for (auto &r : reach(proc->root_case, none, proc)) {
				CombNode to = CombNode(g.net(r.first));
				for (auto &dep : r.second.deps)
					edge(dep.first, to, dep.second);
				// Combinational, and not assigned on every path: the bit
				// keeps its old value on the others.  That is a latch.
				if (!clocked && !r.second.always)
					latches.push_back({to, proc});
				// The block never assigns the bit: all it has is the copy of
				// the variable a frontend puts first (`$0\q = \q`).
				if (r.second.always && r.second.deps.size() == 1 && r.second.deps[0].second)
					only_holds[to] = r.second.deps[0].first;
				if (r.second.x)
					x_sources.push_back({to, XProcess});
			}
			add_async_controls(proc);
			for (auto sync : proc->syncs) {
				bool level = sync->type == RTLIL::SyncType::ST0 || sync->type == RTLIL::SyncType::ST1;
				if (sync->type != RTLIL::SyncType::STa && !level)
					continue; // a clock edge: a register
				for (auto &action : sync->actions) {
					int width = std::min(action.first.size(), action.second.size());
					for (int k = 0; k < width; k++) {
						CombNode to = net_of(action.first[k]);
						if (to != none && level)
							latches.push_back({to, proc}); // an explicit level-sensitive update
						// Two blocks that each write a part of a variable
						// (`re[0][i]` in one, `re[1][i]` in the other) are
						// both read as updating all of it, each one copying
						// the part of the other to itself.  That copy holds
						// nothing: the other block drives those bits.
						auto holds = only_holds.find(net_of(action.second[k]));
						bool no_op = !level && holds != only_holds.end() && holds->second == to;
						if (to != none && net_of(action.second[k]) != none && !no_op)
							latch_copies.push_back({net_of(action.second[k]), to, proc});
						edge(net_of(action.second[k]), to, true);
						if (level)
							for (auto bit : sync->signal)
								edge(net_of(bit), to);
					}
				}
			}
		}
	}

	void mark_x_sources()
	{
		cg.x_source_.assign(g.num_nets() + cg.helpers_.size(), 0);
		for (auto &it : x_sources)
			cg.x_source_[it.first] |= uint8_t(it.second);
		// A cell with a constant `x` on an input gives `x` on its outputs:
		// `sel ? a : 'x` is a mux with an `x` arm.
		for (auto cell : g.module()->cells()) {
			if (g.module()->design->module(cell->type) != nullptr)
				continue;
			bool has_x = false;
			// A mux whose select is a constant only gives its selected
			// input: `(i == 0) ? first : prev[i-1]`, unrolled for i = 0,
			// has an `x` on the input it never takes.
			RTLIL::IdString only;
			if (cell->type == ID($mux)) {
				RTLIL::State sel = const_value(cell->getPort(ID::S)[0]);
				if (sel == RTLIL::State::S0 || sel == RTLIL::State::S1)
					only = sel == RTLIL::State::S1 ? ID::B : ID::A;
			}
			// A memory read port that is not clocked has `x` on its clock,
			// enable and reset pins: that is how RTLIL writes "none", not
			// an unknown value.  Only its address makes what it reads.
			if (cell->type.in(ID($memrd), ID($memrd_v2)))
				only = ID::ADDR;
			for (auto &conn : cell->connections())
				if (cell->input(conn.first) && (only.empty() || conn.first == only))
					for (auto bit : conn.second)
						has_x = has_x || (bit.wire == nullptr && bit.data == RTLIL::State::Sx);
			if (!has_x)
				continue;
			for (auto &conn : cell->connections())
				if (cell->output(conn.first))
					for (auto bit : conn.second)
						if (net_of(bit) != none)
							cg.x_source_[net_of(bit)] |= XCell;
		}
	}

	void mark_latches()
	{
		cg.latch_.assign(g.num_nets() + cg.helpers_.size(), false);
		for (auto &it : latches) {
			cg.latch_[it.first] = true;
			cg.latch_process_[it.first] = it.second;
		}
		// Frontends usually make the old value explicit: the block starts
		// with `$0\q = \q`, and ends with `update \q $0\q`.  When the first
		// survives (no later assignment overwrites it on every path), the
		// variable is copied to itself: the same latch, written out.
		// (read_verilog goes through one more temporary: `$1\q = \q`,
		// `$0\q = $1\q`.)  So: the variable reaches what is copied back
		// into it through plain copies only.
		std::map<CombNode, std::vector<CombNode>> copy_out;
		for (auto &e : edges)
			if (e.copy)
				copy_out[e.from].push_back(e.to);
		auto keeps_itself = [&](CombNode variable, CombNode written_back) {
			std::set<CombNode> seen = {variable};
			std::vector<CombNode> stack = {variable};
			while (!stack.empty() && seen.size() < 64) {
				CombNode n = stack.back();
				stack.pop_back();
				for (CombNode next : copy_out[n]) {
					if (next == written_back)
						return true;
					if (seen.insert(next).second)
						stack.push_back(next);
				}
			}
			return false;
		};
		for (auto &copy : latch_copies) {
			if (!cg.latch_[copy.from] && keeps_itself(copy.to, copy.from)) {
				cg.latch_[copy.from] = true;
				cg.latch_process_[copy.from] = copy.process;
			}
			if (cg.latch_[copy.from] && !cg.latch_[copy.to]) {
				cg.latch_[copy.to] = true;
				cg.latch_process_[copy.to] = copy.process;
			}
		}
		for (auto cell : g.module()->cells())
			if (cell->type.in(ID($dlatch), ID($adlatch), ID($dlatchsr)) || cell->type.begins_with("$_DLATCH"))
				for (auto &conn : cell->connections())
					if (cell->output(conn.first))
						for (auto bit : conn.second)
							if (net_of(bit) != none)
								cg.latch_[net_of(bit)] = true;
	}

	// A multiplexer whose two inputs are the same signal gives that signal
	// whatever the select is: `sel ? clk : clk_n` when test mode has made
	// `clk_n` a copy of `clk` (an inverter bypassed for scan).  The output
	// is then a plain copy, and does not depend on the select.  "The same
	// signal" is looked for through plain copies only.
	struct MuxBit {
		CombNode y, a, b, sel;
	};
	std::vector<MuxBit> muxes;
	void fold_same_input_muxes()
	{
		if (muxes.empty())
			return;
		// node -> the one node it is a plain copy of
		std::unordered_map<CombNode, CombNode> copy_of;
		std::unordered_map<CombNode, int> fanin;
		for (auto &e : edges)
			fanin[e.to]++;
		for (auto &e : edges)
			if (e.copy && !e.latched && !e.async && fanin[e.to] == 1)
				copy_of[e.to] = e.from;
		auto source = [&](CombNode n) {
			for (int hops = 0; hops < 64; hops++) {
				auto it = copy_of.find(n);
				if (it == copy_of.end())
					break;
				n = it->second;
			}
			return n;
		};
		std::set<std::pair<CombNode, CombNode>> drop, copies;
		for (auto &m : muxes) {
			if (m.y == none || m.a == none || m.b == none || m.sel == none || source(m.a) != source(m.b))
				continue;
			// One arc is enough, and two would read as two paths.
			drop.insert({m.sel, m.y});
			copies.insert({m.a, m.y});
			if (m.b != m.a)
				drop.insert({m.b, m.y});
		}
		if (drop.empty())
			return;
		std::vector<Edge> kept;
		kept.reserve(edges.size());
		for (auto &e : edges) {
			if (drop.count({e.from, e.to}))
				continue;
			if (copies.count({e.from, e.to}))
				e.copy = true;
			kept.push_back(e);
		}
		edges.swap(kept);
	}

	// -------------------------------------------------------------- finish
	void pack()
	{
		size_t nodes = g.num_nets() + cg.helpers_.size();
		if (nodes >= kMaxNodes)
			log_error("checkrtl: module %s has %zu nets and cells, more than the %zu the combinational graph can number.\n",
				  g.module()->name.unescape().c_str(), nodes, kMaxNodes);
		cg.out_start_.assign(nodes + 1, 0);
		for (auto &e : edges)
			cg.out_start_[e.from + 1]++;
		for (size_t i = 0; i < nodes; i++)
			cg.out_start_[i + 1] += cg.out_start_[i];
		cg.arcs_.resize(edges.size());
		std::vector<uint32_t> next(cg.out_start_.begin(), cg.out_start_.end() - 1);
		for (auto &e : edges)
			cg.arcs_[next[e.from]++] = Arc{e.to, e.copy, e.latched, e.async};
		// The same arcs, by destination.
		cg.in_start_.assign(nodes + 1, 0);
		for (auto &e : edges)
			cg.in_start_[e.to + 1]++;
		for (size_t i = 0; i < nodes; i++)
			cg.in_start_[i + 1] += cg.in_start_[i];
		cg.in_arcs_.resize(edges.size());
		next.assign(cg.in_start_.begin(), cg.in_start_.end() - 1);
		for (auto &e : edges)
			cg.in_arcs_[next[e.to]++] = Arc{e.from, e.copy, e.latched, e.async};
		edges.clear();
		edges.shrink_to_fit();
	}

	// Which input port bits each output port bit depends on: one forward
	// search per input bit.  A search costs what the bit reaches, which is
	// little for most bits of a wide port (a data bit stops at a register;
	// only a reset or an enable reaches every output), so the searches are
	// counted as they go, not estimated from the size of the module: the
	// arcs they walk (time) and the dependencies they record (memory).  When
	// either count passes its budget, the bits that are left of a port are
	// searched together, and an output is then said to depend on every one
	// of them (more arcs than there really are: a loop that goes through
	// such a group may not exist).
	void summarize()
	{
		std::vector<RTLIL::Wire *> inputs;
		std::vector<std::vector<BitId>> outputs_of_net(g.num_nets());
		for (auto wire : g.wires()) {
			if (wire->port_input)
				inputs.push_back(wire);
			if (wire->port_output)
				for (int i = 0; i < wire->width; i++)
					outputs_of_net[g.net(g.wire_base(wire) + i)].push_back(g.wire_base(wire) + i);
		}
		// The register block of Caliptra's key vault, the largest seen (a
		// 13,000-bit port), walks 3e8 arcs.
		const uint64_t walk_budget = 4000000000ULL, record_budget = 200000000;
		uint64_t walked = 0, recorded = 0;
		std::vector<uint32_t> seen(cg.num_nodes(), 0);
		uint32_t stamp = 0;
		std::vector<CombNode> stack;
		// The searches start from a group of input bits (one bit, or a whole
		// port in a module too large to search bit by bit) and record the
		// group, not its bits, on each output they reach.
		std::unordered_map<BitId, std::vector<uint32_t>> unlatched_deps, data_deps;
		uint32_t group = 0;
		// The same search, stopping at latches: the outputs an input reaches
		// WITHOUT going through a latch of this module.
		auto search_unlatched = [&](const std::vector<BitId> &from) {
			stamp++;
			stack.clear();
			for (BitId bit : from) {
				CombNode n = CombNode(g.net(bit));
				if (seen[n] != stamp) {
					seen[n] = stamp;
					stack.push_back(n);
				}
			}
			while (!stack.empty()) {
				CombNode n = stack.back();
				stack.pop_back();
				if (cg.is_net(n))
					for (BitId out : outputs_of_net[n])
						unlatched_deps[out].push_back(group);
				for (auto &arc : cg.out(n))
					if (seen[arc.to] != stamp && !arc.latched && !cg.is_latch(arc.to)) {
						seen[arc.to] = stamp;
						stack.push_back(arc.to);
					}
			}
		};
		// And without any asynchronous control of a register on the way.
		auto search_data = [&](const std::vector<BitId> &from) {
			stamp++;
			stack.clear();
			for (BitId bit : from) {
				CombNode n = CombNode(g.net(bit));
				if (seen[n] != stamp) {
					seen[n] = stamp;
					stack.push_back(n);
				}
			}
			while (!stack.empty()) {
				CombNode n = stack.back();
				stack.pop_back();
				if (cg.is_net(n))
					for (BitId out : outputs_of_net[n])
						data_deps[out].push_back(group);
				for (auto &arc : cg.out(n))
					if (seen[arc.to] != stamp && !arc.async) {
						seen[arc.to] = stamp;
						stack.push_back(arc.to);
					}
			}
		};
		auto search = [&](const std::vector<BitId> &from) {
			stamp++;
			stack.clear();
			for (BitId bit : from) {
				CombNode n = CombNode(g.net(bit));
				if (seen[n] != stamp) {
					seen[n] = stamp;
					stack.push_back(n);
				}
			}
			while (!stack.empty()) {
				CombNode n = stack.back();
				stack.pop_back();
				if (cg.is_net(n))
					for (BitId out : outputs_of_net[n])
						cg.output_deps_[out].push_back(group), recorded++;
				walked += 1 + cg.out(n).size();
				for (auto &arc : cg.out(n))
					if (seen[arc.to] != stamp) {
						seen[arc.to] = stamp;
						stack.push_back(arc.to);
					}
			}
		};
		// An output that is a plain copy of one input: walk back while the
		// value arrives unchanged from exactly one place.
		for (auto wire : g.wires()) {
			if (!wire->port_output)
				continue;
			for (int i = 0; i < wire->width; i++) {
				BitId out = g.wire_base(wire) + i;
				CombNode cur = CombNode(g.net(out));
				for (int steps = 0; steps < 256; steps++) {
					Range<Arc> preds = cg.in(cur);
					if (preds.empty()) {
						for (BitId bit : g.net_bits(NetId(cur)))
							for (auto &pin : g.drivers(bit))
								if (pin.role == PinRole::PortInput && bit != out)
									cg.output_copy_of_[out] = bit;
						break;
					}
					if (preds.size() != 1 || !preds[0].copy)
						break;
					cur = preds[0].to;
				}
			}
		}
		for (auto wire : inputs) {
			BitId base = g.wire_base(wire);
			for (int i = 0; i < wire->width; i++) {
				// Over the budget: the rest of the port as one group.
				int width = walked < walk_budget && recorded < record_budget ? 1 : wire->width - i;
				std::vector<BitId> bits;
				for (int k = 0; k < width; k++)
					bits.push_back(base + i + k);
				group = uint32_t(cg.dep_groups_.size());
				cg.dep_groups_.push_back({base + i, uint32_t(width)});
				search(bits);
				search_unlatched(bits);
				search_data(bits);
				i += width - 1;
			}
		}
		// Kept: the dependencies that are NOT in the restricted search.
		auto keep_rest = [&](std::unordered_map<BitId, std::vector<uint32_t>> &found, std::unordered_map<BitId, std::vector<uint32_t>> &rest) {
			std::vector<uint32_t> all;
			for (auto &it : cg.output_deps_) {
				it.second.shrink_to_fit();
				all = it.second;
				std::sort(all.begin(), all.end());
				std::vector<uint32_t> &in = found[it.first];
				std::sort(in.begin(), in.end());
				std::vector<uint32_t> only;
				std::set_difference(all.begin(), all.end(), in.begin(), in.end(), std::back_inserter(only));
				if (!only.empty())
					rest[it.first] = std::move(only);
				std::vector<uint32_t>().swap(in);
			}
		};
		keep_rest(unlatched_deps, cg.latched_only_deps_);
		keep_rest(data_deps, cg.async_only_deps_);
	}
};

CombGraph::CombGraph(const ModuleGraph &graph, const DesignGraph &design, const DesignCombGraph &children) : graph_(graph)
{
	Builder builder(*this);
	if (design.constants() != nullptr && (builder.kconst = design.constants()->of(&graph)) != nullptr) {
		const_.assign(graph.num_nets(), false);
		for (size_t n = 0; n < graph.num_nets(); n++)
			const_[n] = (*builder.kconst)[n] != DesignConstants::kUnknown;
	}
	builder.add_cells(design, children);
	builder.add_processes();
	builder.fold_same_input_muxes();
	builder.mark_latches();
	builder.mark_x_sources();
	builder.pack();
	builder.summarize();
}

std::string CombGraph::describe_helper(CombNode node) const
{
	const Helper &h = helpers_[node - graph_.num_nets()];
	if (h.cell != nullptr)
		return stringf("cell %s (%s)", h.cell->name.unescape(), h.cell->type.unescape());
	return stringf("process %s", h.process->name.unescape());
}

BitId CombGraph::output_copy_of(BitId output_bit) const
{
	auto it = output_copy_of_.find(output_bit);
	return it == output_copy_of_.end() ? BitId(-1) : it->second;
}

void CombGraph::drop_port_deps()
{
	std::unordered_map<BitId, std::vector<uint32_t>>().swap(output_deps_);
	std::unordered_map<BitId, std::vector<uint32_t>>().swap(latched_only_deps_);
	std::unordered_map<BitId, std::vector<uint32_t>>().swap(async_only_deps_);
	std::vector<PortDep>().swap(dep_groups_);
	std::unordered_map<BitId, BitId>().swap(output_copy_of_);
}

DesignCombGraph::DesignCombGraph(const DesignGraph &design)
{
	// A module needs the graphs of the modules it instantiates (an instance
	// stands as its input-to-output dependencies), and nothing else: the
	// modules of one level of the hierarchy are built together, the leaves
	// first.  Every slot exists before the first thread starts, so the map
	// itself is only read.
	std::vector<const ModuleGraph *> order = design.bottom_up();
	std::unordered_map<const ModuleGraph *, int> level;
	std::vector<std::vector<const ModuleGraph *>> levels;
	for (auto graph : order) {
		int l = 0;
		for (auto cell : graph->module()->cells())
			if (RTLIL::Module *child = graph->module()->design->module(cell->type))
				if (const ModuleGraph *child_graph = design.graph(child))
					l = std::max(l, level[child_graph] + 1);
		level[graph] = l;
		if (size_t(l) >= levels.size())
			levels.resize(l + 1);
		levels[l].push_back(graph);
		graphs_[graph] = nullptr;
	}
	for (auto &same_level : levels) {
		std::vector<std::unique_ptr<CombGraph> *> slots;
		for (auto graph : same_level)
			slots.push_back(&graphs_[graph]);
		parallel_for(same_level.size(), [&](size_t i) { *slots[i] = std::make_unique<CombGraph>(*same_level[i], design, *this); });
	}
	for (auto &it : graphs_)
		if (it.second)
			it.second->drop_port_deps();
}

const CombGraph *DesignCombGraph::of(const ModuleGraph *graph) const
{
	auto it = graphs_.find(graph);
	return it == graphs_.end() ? nullptr : it->second.get();
}

CombGraph *DesignCombGraph::mutable_of(const ModuleGraph *graph)
{
	auto it = graphs_.find(graph);
	return it == graphs_.end() ? nullptr : it->second.get();
}

} // namespace checkrtl
YOSYS_NAMESPACE_END
