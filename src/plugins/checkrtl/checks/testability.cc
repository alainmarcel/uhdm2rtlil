// checkrtl rule `testability`: the least controllable and the least observable
// signals of every module.
//
// An information measure, after the functional-level testability measures of
// the 1980s (Dussault, "A testability measure", 1978; Agrawal, "An
// information theoretic approach to digital fault testing", 1981; Thearling
// and Abraham, "An easily computed functional level testability measure",
// ITC 1989):
//
//  * controllability of a bit: the entropy of its value when the inputs of
//    the module are random, H(p) = -p log2 p - (1-p) log2 (1-p), where p is
//    the probability that the bit is 1.  1 for a bit that is 0 or 1 equally
//    often; near 0 for the output of a wide comparison, which is almost
//    always 0: random patterns hardly ever set it.
//  * observability of a bit: the fraction of its information that reaches an
//    output of the module, the product along the best path of the
//    probability that each piece of logic lets a change through (the other
//    input of an AND at 1, a multiplexer selecting it ...).
//
// Both are estimates: signals are taken as independent (reconvergent fanout
// is not modelled), a process is read as the mixture of its branches, and a
// register passes its input on, iterated to a fixed point.  The measure is
// local to the module: its inputs are random, its outputs observed, and so
// are the outputs and inputs of the instances in it.
//
// The rule reports, per module, the `testability_points` signals with the
// lowest controllability and the ones with the lowest observability, among
// the signals the designer wrote.  A signal that is a constant, or that
// nothing observes at all, is left to the rules `stuck`, `unused` and `dead`.
// They are candidates for a test point, not errors: only with -rule
// testability.
//
// -testability-measure scoap ranks by SCOAP's counts instead (Goldstein,
// 1979), extended from gates to the word-level operators; see Scoap below.
// Each finding gives both figures.

#include <cmath>

#include "../check.h"
#include "kernel/celltypes.h"
#include "kernel/ff.h"
#include "kernel/sigtools.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

namespace {

double entropy(double p)
{
	if (p <= 0.0 || p >= 1.0)
		return 0.0;
	return -(p * std::log2(p) + (1.0 - p) * std::log2(1.0 - p));
}

struct Analysis {
	RTLIL::Module *module;
	SigMap sigmap;
	dict<RTLIL::SigBit, int> index;
	std::vector<double> prob, obs;
	std::vector<bool> fixed; // a module input: stays at 1/2

	// The id of each wire bit, once it has been asked for: the analysis asks
	// for the same bits on every round, and `sigmap` and `index` are two
	// hash lookups of a SigBit each time.  kUnseen until then.
	const ModuleGraph &graph;
	std::vector<int> seen;
	static constexpr int kUnseen = -2;

	explicit Analysis(const ModuleGraph &g) : module(g.module()), sigmap(g.module()), graph(g), seen(g.num_bits(), kUnseen) {}

	int id(RTLIL::SigBit bit)
	{
		if (bit.wire == nullptr)
			return -1;
		int &slot = seen[graph.bit_id(bit)];
		if (slot != kUnseen)
			return slot;
		bit = sigmap(bit);
		if (bit.wire == nullptr)
			return slot = -1;
		auto it = index.find(bit);
		if (it != index.end())
			return slot = it->second;
		int n = int(prob.size());
		index[bit] = n;
		prob.push_back(0.5);
		obs.push_back(0.0);
		fixed.push_back(false);
		return slot = n;
	}
	double p(RTLIL::SigBit bit)
	{
		int n = id(bit);
		if (n >= 0)
			return prob[n];
		if (bit.wire != nullptr)
			bit = sigmap(bit); // a wire tied to a constant
		return bit.data == RTLIL::State::S1 ? 1.0 : bit.data == RTLIL::State::S0 ? 0.0 : 0.5;
	}
	double delta = 0;
	void set(RTLIL::SigBit bit, double value)
	{
		int n = id(bit);
		if (n < 0 || fixed[n])
			return;
		value = std::min(1.0, std::max(0.0, value));
		delta = std::max(delta, std::fabs(prob[n] - value));
		prob[n] = value;
	}
	double o(RTLIL::SigBit bit)
	{
		int n = id(bit);
		return n < 0 ? 0.0 : obs[n];
	}
	void see(RTLIL::SigBit bit, double value)
	{
		int n = id(bit);
		if (n < 0)
			return;
		value = std::min(1.0, std::max(0.0, value));
		if (value > obs[n] + 1e-9) {
			delta = std::max(delta, value - obs[n]);
			obs[n] = value;
		}
	}
	double max_obs(const RTLIL::SigSpec &sig)
	{
		double best = 0;
		for (auto bit : sig)
			best = std::max(best, o(bit));
		return best;
	}

	// An operand, extended to `width` the way the cell does.
	static RTLIL::SigSpec operand(RTLIL::Cell *cell, const RTLIL::IdString &port, const RTLIL::IdString &sign, int width)
	{
		RTLIL::SigSpec sig = cell->getPort(port);
		bool is_signed = cell->hasParam(sign) && cell->getParam(sign).as_bool();
		sig.extend_u0(width, is_signed);
		return sig;
	}
	double any(const RTLIL::SigSpec &sig) // P(sig != 0)
	{
		double none = 1;
		for (auto bit : sig)
			none *= 1.0 - p(bit);
		return 1.0 - none;
	}
	double differ(RTLIL::SigBit a, RTLIL::SigBit b)
	{
		double pa = p(a), pb = p(b);
		return pa * (1 - pb) + pb * (1 - pa);
	}

	// --- cells: probabilities, forward ---------------------------------------
	void forward(RTLIL::Cell *cell)
	{
		const RTLIL::IdString &type = cell->type;
		if (cell->is_builtin_ff()) {
			FfData ff(nullptr, cell);
			for (int i = 0; i < ff.width; i++) {
				double q = p(ff.sig_q[i]);
				double next = ff.has_clk || ff.has_aload ? p(ff.has_clk ? ff.sig_d[i] : ff.sig_ad[i]) : q;
				if (ff.has_aload && !ff.has_clk) {
					double load = p(ff.sig_aload[0]);
					if (!ff.pol_aload)
						load = 1 - load;
					next = load * next + (1 - load) * q;
				}
				if (ff.has_ce) {
					double en = p(ff.sig_ce[0]);
					if (!ff.pol_ce)
						en = 1 - en;
					next = en * next + (1 - en) * q;
				}
				if (ff.has_srst) {
					double rst = p(ff.sig_srst[0]);
					if (!ff.pol_srst)
						rst = 1 - rst;
					double value = ff.val_srst[i] == RTLIL::State::S1 ? 1.0 : 0.0;
					next = rst * value + (1 - rst) * next;
				}
				set(ff.sig_q[i], next);
			}
			return;
		}
		if (!cell->hasPort(ID::Y))
			return;
		RTLIL::SigSpec y = cell->getPort(ID::Y);
		int width = y.size();
		if (type.in(ID($not), ID($pos), ID($neg), ID($buf))) {
			RTLIL::SigSpec a = operand(cell, ID::A, ID::A_SIGNED, width);
			for (int i = 0; i < width; i++)
				set(y[i], type == ID($not) ? 1 - p(a[i]) : p(a[i]));
		} else if (type.in(ID($and), ID($or), ID($xor), ID($xnor))) {
			RTLIL::SigSpec a = operand(cell, ID::A, ID::A_SIGNED, width), b = operand(cell, ID::B, ID::B_SIGNED, width);
			for (int i = 0; i < width; i++) {
				double pa = p(a[i]), pb = p(b[i]);
				double v = type == ID($and) ? pa * pb : type == ID($or) ? 1 - (1 - pa) * (1 - pb) : pa * (1 - pb) + pb * (1 - pa);
				set(y[i], type == ID($xnor) ? 1 - v : v);
			}
		} else if (type.in(ID($reduce_and), ID($reduce_or), ID($reduce_bool), ID($reduce_xor), ID($reduce_xnor), ID($logic_not))) {
			RTLIL::SigSpec a = cell->getPort(ID::A);
			double v;
			if (type == ID($reduce_and)) {
				v = 1;
				for (auto bit : a)
					v *= p(bit);
			} else if (type.in(ID($reduce_xor), ID($reduce_xnor))) {
				v = 0;
				for (auto bit : a)
					v = v * (1 - p(bit)) + p(bit) * (1 - v);
				if (type == ID($reduce_xnor))
					v = 1 - v;
			} else
				v = type == ID($logic_not) ? 1 - any(a) : any(a);
			for (int i = 0; i < width; i++)
				set(y[i], i == 0 ? v : 0.0);
		} else if (type.in(ID($logic_and), ID($logic_or))) {
			double a = any(cell->getPort(ID::A)), b = any(cell->getPort(ID::B));
			for (int i = 0; i < width; i++)
				set(y[i], i != 0 ? 0.0 : type == ID($logic_and) ? a * b : 1 - (1 - a) * (1 - b));
		} else if (type.in(ID($eq), ID($ne), ID($eqx), ID($nex))) {
			int n = std::max(cell->getPort(ID::A).size(), cell->getPort(ID::B).size());
			RTLIL::SigSpec a = operand(cell, ID::A, ID::A_SIGNED, n), b = operand(cell, ID::B, ID::B_SIGNED, n);
			double same = 1;
			for (int i = 0; i < n; i++)
				same *= 1 - differ(a[i], b[i]);
			for (int i = 0; i < width; i++)
				set(y[i], i != 0 ? 0.0 : type.in(ID($eq), ID($eqx)) ? same : 1 - same);
		} else if (type.in(ID($lt), ID($le), ID($gt), ID($ge))) {
			for (int i = 0; i < width; i++)
				set(y[i], i == 0 ? 0.5 : 0.0);
		} else if (type.in(ID($add), ID($sub))) {
			RTLIL::SigSpec a = operand(cell, ID::A, ID::A_SIGNED, width), b = operand(cell, ID::B, ID::B_SIGNED, width);
			double carry = type == ID($sub) ? 1.0 : 0.0;
			for (int i = 0; i < width; i++) {
				double pa = p(a[i]), pb = type == ID($sub) ? 1 - p(b[i]) : p(b[i]);
				double x = pa * (1 - pb) + pb * (1 - pa);
				set(y[i], x * (1 - carry) + carry * (1 - x));
				carry = pa * pb + carry * x;
			}
		} else if (type.in(ID($shl), ID($shr), ID($sshl), ID($sshr), ID($shift), ID($shiftx))) {
			RTLIL::SigSpec a = cell->getPort(ID::A), b = cell->getPort(ID::B);
			if (b.is_fully_const() && b.size() <= 30) {
				int amount = b.as_int(type.in(ID($shift), ID($shiftx)) && cell->getParam(ID::B_SIGNED).as_bool());
				if (type.in(ID($shl), ID($sshl)))
					amount = -amount;
				for (int i = 0; i < width; i++) {
					int from = i + amount;
					set(y[i], from >= 0 && from < a.size() ? p(a[from]) : 0.0);
				}
			} else {
				double mean = 0;
				for (auto bit : a)
					mean += p(bit);
				mean = a.size() > 0 ? mean / a.size() : 0.0;
				for (int i = 0; i < width; i++)
					set(y[i], mean);
			}
		} else if (type == ID($mux)) {
			RTLIL::SigSpec a = cell->getPort(ID::A), b = cell->getPort(ID::B);
			double s = p(cell->getPort(ID::S)[0]);
			for (int i = 0; i < width; i++)
				set(y[i], (1 - s) * p(a[i]) + s * p(b[i]));
		} else if (type == ID($pmux)) {
			RTLIL::SigSpec a = cell->getPort(ID::A), b = cell->getPort(ID::B), s = cell->getPort(ID::S);
			for (int i = 0; i < width; i++) {
				double none = 1, v = 0;
				for (int k = 0; k < s.size(); k++) {
					double sk = p(s[k]);
					v += none * sk * p(b[k * width + i]);
					none *= 1 - sk;
				}
				set(y[i], v + none * p(a[i]));
			}
		} else if (type == ID($tribuf)) {
			RTLIL::SigSpec a = cell->getPort(ID::A);
			for (int i = 0; i < width; i++)
				set(y[i], p(a[i]));
		}
		// Anything else (arithmetic, memories, instances): its outputs stay
		// at 1/2.
	}

	// --- cells: observability, backward --------------------------------------
	void backward(RTLIL::Cell *cell)
	{
		const RTLIL::IdString &type = cell->type;
		if (cell->is_builtin_ff()) {
			FfData ff(nullptr, cell);
			double worst = 0;
			for (int i = 0; i < ff.width; i++) {
				double q = o(ff.sig_q[i]);
				if (ff.has_clk)
					see(ff.sig_d[i], q);
				if (ff.has_aload)
					see(ff.sig_ad[i], q);
				worst = std::max(worst, q * 0.5);
			}
			for (auto *sig : {&ff.sig_ce, &ff.sig_srst, &ff.sig_arst, &ff.sig_aload})
				for (auto bit : *sig)
					see(bit, worst);
			return;
		}
		if (!cell->hasPort(ID::Y)) {
			// Something with an effect outside (a memory write, a $print, a
			// $check) or an instance: what goes into it is observed.
			for (auto &conn : cell->connections())
				if (!cell->output(conn.first))
					for (auto bit : conn.second)
						see(bit, 1.0);
			return;
		}
		RTLIL::SigSpec y = cell->getPort(ID::Y);
		int width = y.size();
		if (type.in(ID($not), ID($pos), ID($neg), ID($buf), ID($tribuf))) {
			RTLIL::SigSpec a = cell->getPort(ID::A);
			for (int i = 0; i < std::min(width, a.size()); i++)
				see(a[i], o(y[i]));
			if (type == ID($tribuf))
				for (auto bit : cell->getPort(ID::EN))
					see(bit, max_obs(y));
		} else if (type.in(ID($and), ID($or), ID($xor), ID($xnor))) {
			RTLIL::SigSpec a = operand(cell, ID::A, ID::A_SIGNED, width), b = operand(cell, ID::B, ID::B_SIGNED, width);
			for (int i = 0; i < width; i++) {
				double pa = p(a[i]), pb = p(b[i]), oy = o(y[i]);
				see(a[i], oy * (type == ID($and) ? pb : type == ID($or) ? 1 - pb : 1.0));
				see(b[i], oy * (type == ID($and) ? pa : type == ID($or) ? 1 - pa : 1.0));
			}
		} else if (type.in(ID($reduce_and), ID($reduce_or), ID($reduce_bool), ID($reduce_xor), ID($reduce_xnor), ID($logic_not))) {
			RTLIL::SigSpec a = cell->getPort(ID::A);
			double oy = o(y[0]);
			for (int i = 0; i < a.size(); i++) {
				double others = 1;
				if (!type.in(ID($reduce_xor), ID($reduce_xnor)))
					for (int j = 0; j < a.size(); j++)
						if (j != i)
							others *= type == ID($reduce_and) ? p(a[j]) : 1 - p(a[j]);
				see(a[i], oy * others);
			}
		} else if (type.in(ID($logic_and), ID($logic_or))) {
			RTLIL::SigSpec a = cell->getPort(ID::A), b = cell->getPort(ID::B);
			double oy = o(y[0]), pa = any(a), pb = any(b);
			auto side = [&](const RTLIL::SigSpec &sig, double other) {
				for (int i = 0; i < sig.size(); i++) {
					double quiet = 1;
					for (int j = 0; j < sig.size(); j++)
						if (j != i)
							quiet *= 1 - p(sig[j]);
					see(sig[i], oy * quiet * (type == ID($logic_and) ? other : 1 - other));
				}
			};
			side(a, pb);
			side(b, pa);
		} else if (type.in(ID($eq), ID($ne), ID($eqx), ID($nex))) {
			int n = std::max(cell->getPort(ID::A).size(), cell->getPort(ID::B).size());
			RTLIL::SigSpec a = operand(cell, ID::A, ID::A_SIGNED, n), b = operand(cell, ID::B, ID::B_SIGNED, n);
			double oy = o(y[0]);
			for (int i = 0; i < n; i++) {
				double others = 1;
				for (int j = 0; j < n; j++)
					if (j != i)
						others *= 1 - differ(a[j], b[j]);
				see(a[i], oy * others);
				see(b[i], oy * others);
			}
		} else if (type.in(ID($add), ID($sub))) {
			RTLIL::SigSpec a = operand(cell, ID::A, ID::A_SIGNED, width), b = operand(cell, ID::B, ID::B_SIGNED, width);
			for (int i = 0; i < width; i++) {
				see(a[i], o(y[i]));
				see(b[i], o(y[i]));
			}
		} else if (type == ID($mux)) {
			RTLIL::SigSpec a = cell->getPort(ID::A), b = cell->getPort(ID::B);
			RTLIL::SigBit sel = cell->getPort(ID::S)[0];
			double s = p(sel), through = 0;
			for (int i = 0; i < width; i++) {
				see(a[i], o(y[i]) * (1 - s));
				see(b[i], o(y[i]) * s);
				through = std::max(through, o(y[i]) * differ(a[i], b[i]));
			}
			see(sel, through);
		} else if (type == ID($pmux)) {
			RTLIL::SigSpec a = cell->getPort(ID::A), b = cell->getPort(ID::B), s = cell->getPort(ID::S);
			double none = 1;
			for (int k = 0; k < s.size(); k++) {
				double sk = p(s[k]), through = 0;
				for (int i = 0; i < width; i++) {
					see(b[k * width + i], o(y[i]) * none * sk);
					through = std::max(through, o(y[i]) * differ(a[i], b[k * width + i]));
				}
				see(s[k], through);
				none *= 1 - sk;
			}
			for (int i = 0; i < width; i++)
				see(a[i], o(y[i]) * none);
		} else if (type.in(ID($shl), ID($shr), ID($sshl), ID($sshr), ID($shift), ID($shiftx))) {
			RTLIL::SigSpec a = cell->getPort(ID::A), b = cell->getPort(ID::B);
			if (b.is_fully_const() && b.size() <= 30) {
				int amount = b.as_int(type.in(ID($shift), ID($shiftx)) && cell->getParam(ID::B_SIGNED).as_bool());
				if (type.in(ID($shl), ID($sshl)))
					amount = -amount;
				for (int i = 0; i < width; i++)
					if (i + amount >= 0 && i + amount < a.size())
						see(a[i + amount], o(y[i]));
			} else {
				double best = max_obs(y);
				for (auto bit : a)
					see(bit, best);
				for (auto bit : b)
					see(bit, best * 0.5);
			}
		} else {
			// Comparisons, arithmetic, memories, instances: a change of an
			// input shows half the time.
			double best = max_obs(y) * 0.5;
			bool opaque = !yosys_celltypes.cell_evaluable(type);
			for (auto &conn : cell->connections())
				if (conn.first != ID::Y && !cell->output(conn.first))
					for (auto bit : conn.second)
						see(bit, opaque ? 1.0 : best);
		}
	}

	// --- processes ------------------------------------------------------------
	using Env = std::map<int, double>;

	double match(const RTLIL::SigSpec &signal, const RTLIL::SigSpec &compare)
	{
		double same = 1;
		for (int i = 0; i < std::min(signal.size(), compare.size()); i++) {
			RTLIL::SigBit c = compare[i];
			if (c.wire == nullptr && c.data != RTLIL::State::S0 && c.data != RTLIL::State::S1)
				continue; // a don't-care of a casez
			same *= 1 - differ(signal[i], c);
		}
		return same;
	}
	void forward_case(const RTLIL::CaseRule *rule, Env &env)
	{
		for (auto &action : rule->actions) {
			RTLIL::SigSpec lhs = action.first, rhs = action.second;
			for (int i = 0; i < std::min(lhs.size(), rhs.size()); i++) {
				int n = id(lhs[i]);
				if (n >= 0)
					env[n] = p(rhs[i]);
			}
		}
		for (auto sw : rule->switches) {
			double remaining = 1;
			std::vector<std::pair<double, Env>> branches;
			for (auto cs : sw->cases) {
				double hit = cs->compare.empty() ? 1.0 : 0.0;
				double miss = 1;
				for (auto &compare : cs->compare)
					miss *= 1 - match(sw->signal, compare);
				if (!cs->compare.empty())
					hit = 1 - miss;
				Env branch;
				forward_case(cs, branch);
				branches.push_back({remaining * hit, std::move(branch)});
				remaining *= 1 - hit;
			}
			std::set<int> assigned;
			for (auto &b : branches)
				for (auto &it : b.second)
					assigned.insert(it.first);
			for (int n : assigned) {
				// Where no branch assigns it: what it had before the switch,
				// or the value it keeps.
				double before = env.count(n) ? env[n] : prob[n];
				double v = remaining * before;
				for (auto &b : branches) {
					auto it = b.second.find(n);
					v += b.first * (it != b.second.end() ? it->second : before);
				}
				env[n] = v;
			}
		}
	}
	// Appends the bits assigned below `rule` to `assigned`, for the conditions
	// above them.  One list for the whole process, used as a stack: a switch
	// looks at what its cases added.  (A set per switch, merged into the one
	// above, made a deep process cost its depth times its size.)
	//
	// The walk goes against the order of the text, the last statement first:
	// what is seen flows from what is assigned last to what it was computed
	// from, and a chain of assignments is then done in one pass instead of
	// one pass per link.
	void backward_case(const RTLIL::CaseRule *rule, double path, std::vector<int> &assigned)
	{
		for (auto sw_it = rule->switches.rbegin(); sw_it != rule->switches.rend(); ++sw_it) {
			auto sw = *sw_it;
			size_t below = assigned.size();
			double remaining = 1;
			std::vector<double> paths;
			for (auto cs : sw->cases) {
				double hit = 1.0, miss = 1;
				for (auto &compare : cs->compare)
					miss *= 1 - match(sw->signal, compare);
				if (!cs->compare.empty())
					hit = 1 - miss;
				paths.push_back(path * remaining * hit);
				remaining *= 1 - hit;
			}
			for (size_t k = sw->cases.size(); k-- > 0;)
				backward_case(sw->cases[k], paths[k], assigned);
			double best = 0;
			for (size_t i = below; i < assigned.size(); i++)
				best = std::max(best, obs[assigned[i]]);
			for (auto bit : sw->signal)
				see(bit, path * best * 0.5);
			for (auto cs : sw->cases)
				for (auto &compare : cs->compare)
					for (auto bit : compare)
						see(bit, path * best * 0.5);
		}
		for (auto it = rule->actions.rbegin(); it != rule->actions.rend(); ++it) {
			const RTLIL::SigSpec &lhs = it->first, &rhs = it->second;
			for (int i = 0; i < std::min(lhs.size(), rhs.size()); i++) {
				see(rhs[i], path * o(lhs[i]));
				int n = id(lhs[i]);
				if (n >= 0)
					assigned.push_back(n);
			}
		}
	}
	const RTLIL::CaseRule *body(const ModuleGraph &graph, RTLIL::Process *proc)
	{
		// Past the tests of the asynchronous controls: they are not active.
		ProcessTiming timing = process_timing(graph, proc);
		return timing.clocked && timing.clocked_body != nullptr ? timing.clocked_body : &proc->root_case;
	}
	void forward(const ModuleGraph &graph, RTLIL::Process *proc)
	{
		Env env;
		forward_case(body(graph, proc), env);
		for (auto &it : env) {
			if (fixed[it.first])
				continue;
			delta = std::max(delta, std::fabs(prob[it.first] - it.second));
			prob[it.first] = std::min(1.0, std::max(0.0, it.second));
		}
		for (auto sync : proc->syncs)
			for (auto &action : sync->actions) {
				RTLIL::SigSpec lhs = action.first, rhs = action.second;
				for (int i = 0; i < std::min(lhs.size(), rhs.size()); i++)
					set(lhs[i], p(rhs[i]));
			}
	}
	void backward(const ModuleGraph &graph, RTLIL::Process *proc)
	{
		for (auto sync : proc->syncs) {
			for (auto &action : sync->actions) {
				RTLIL::SigSpec lhs = action.first, rhs = action.second;
				for (int i = 0; i < std::min(lhs.size(), rhs.size()); i++)
					see(rhs[i], o(lhs[i]));
			}
			for (auto &memwr : sync->mem_write_actions)
				for (auto *sig : {&memwr.address, &memwr.data, &memwr.enable})
					for (auto bit : *sig)
						see(bit, 1.0);
		}
		std::vector<int> assigned;
		backward_case(body(graph, proc), 1.0, assigned);
	}
};

// --- SCOAP ------------------------------------------------------------------
// Goldstein's counts (SCOAP, 1979), on the word-level cells: CC0 / CC1 of a
// bit is the least number of signals that have to be set to make it 0 / 1,
// and CO the least number to set for a change of it to show at an output.
// An input costs 1; every cell and every register on the way adds 1.  The
// gate rules are extended to the operators: a comparison needs every bit
// pair to agree, an adder is a chain of full adders, a multiplexer needs its
// select, a process branch needs its conditions.  The other arithmetic
// operators are counted as needing every input bit.
struct Scoap {
	static constexpr uint32_t INF = 1000000000;
	RTLIL::Module *module;
	SigMap sigmap;
	dict<RTLIL::SigBit, int> index;
	std::vector<uint32_t> cc[2], co;
	bool changed = false;

	// As in Analysis: the id of each wire bit, once it has been asked for.
	const ModuleGraph &graph;
	std::vector<int> seen;
	static constexpr int kUnseen = -2;

	explicit Scoap(const ModuleGraph &g) : module(g.module()), sigmap(g.module()), graph(g), seen(g.num_bits(), kUnseen) {}

	static uint32_t add(uint32_t a, uint32_t b) { return a >= INF || b >= INF ? INF : std::min<uint32_t>(INF, a + b); }
	int id(RTLIL::SigBit bit)
	{
		if (bit.wire == nullptr)
			return -1;
		int &slot = seen[graph.bit_id(bit)];
		if (slot != kUnseen)
			return slot;
		bit = sigmap(bit);
		if (bit.wire == nullptr)
			return slot = -1;
		auto it = index.find(bit);
		if (it != index.end())
			return slot = it->second;
		int n = int(co.size());
		index[bit] = n;
		cc[0].push_back(INF);
		cc[1].push_back(INF);
		co.push_back(INF);
		return slot = n;
	}
	uint32_t c(RTLIL::SigBit bit, int value)
	{
		int n = id(bit);
		if (n >= 0)
			return cc[value][n];
		if (bit.wire != nullptr)
			bit = sigmap(bit); // a wire tied to a constant
		{
			if (bit.data == RTLIL::State::S0 || bit.data == RTLIL::State::S1)
				return (bit.data == RTLIL::State::S1) == (value == 1) ? 0 : INF;
			return 0; // x: whatever is wanted
		}
	}
	uint32_t either(RTLIL::SigBit bit) { return std::min(c(bit, 0), c(bit, 1)); }
	void setc(RTLIL::SigBit bit, int value, uint32_t cost)
	{
		int n = id(bit);
		if (n >= 0 && cost < cc[value][n]) {
			cc[value][n] = cost;
			changed = true;
		}
	}
	uint32_t o(RTLIL::SigBit bit)
	{
		int n = id(bit);
		return n < 0 ? INF : co[n];
	}
	void see(RTLIL::SigBit bit, uint32_t cost)
	{
		int n = id(bit);
		if (n >= 0 && cost < co[n]) {
			co[n] = cost;
			changed = true;
		}
	}
	uint32_t min_obs(const RTLIL::SigSpec &sig)
	{
		uint32_t best = INF;
		for (auto bit : sig)
			best = std::min(best, o(bit));
		return best;
	}
	// The saturating sum of a list of costs, and the same sum with one of
	// them left out: what "every other bit" costs, for each bit in turn,
	// without adding the list up again for each (a reduction over a wide
	// bus was quadratic).  The sum saturates at INF exactly as `add` does:
	// when a term is INF, or when the total reaches it.
	struct Sum {
		uint64_t finite = 0;
		int infinite = 0;
		void term(uint32_t cost)
		{
			if (cost >= INF)
				infinite++;
			else
				finite += cost;
		}
		uint32_t without(uint32_t cost) const
		{
			if (infinite - (cost >= INF ? 1 : 0) > 0)
				return INF;
			uint64_t rest = finite - (cost >= INF ? 0 : cost);
			return rest >= INF ? INF : uint32_t(rest);
		}
	};
	uint32_t all(const RTLIL::SigSpec &sig, int value) // every bit at `value`
	{
		uint32_t sum = 0;
		for (auto bit : sig)
			sum = add(sum, c(bit, value));
		return sum;
	}
	uint32_t one(const RTLIL::SigSpec &sig, int value) // some bit at `value`
	{
		uint32_t best = INF;
		for (auto bit : sig)
			best = std::min(best, c(bit, value));
		return best;
	}
	// a ^ b at `value`.
	uint32_t x(RTLIL::SigBit a, RTLIL::SigBit b, int value)
	{
		return value ? std::min(add(c(a, 1), c(b, 0)), add(c(a, 0), c(b, 1))) : std::min(add(c(a, 0), c(b, 0)), add(c(a, 1), c(b, 1)));
	}
	uint32_t all_inputs(RTLIL::Cell *cell)
	{
		uint32_t sum = 0;
		for (auto &conn : cell->connections())
			if (conn.first != ID::Y && !cell->output(conn.first))
				for (auto bit : conn.second)
					sum = add(sum, either(bit));
		return sum;
	}

	void forward(RTLIL::Cell *cell)
	{
		const RTLIL::IdString &type = cell->type;
		if (cell->is_builtin_ff()) {
			FfData ff(nullptr, cell);
			uint32_t load = 1;
			if (ff.has_ce)
				load = add(load, c(ff.sig_ce[0], ff.pol_ce ? 1 : 0));
			for (int i = 0; i < ff.width; i++)
				for (int v = 0; v < 2; v++) {
					if (ff.has_clk)
						setc(ff.sig_q[i], v, add(c(ff.sig_d[i], v), load));
					if (ff.has_aload)
						setc(ff.sig_q[i], v, add(c(ff.sig_ad[i], v), add(c(ff.sig_aload[0], ff.pol_aload ? 1 : 0), 1)));
					if (ff.has_srst && (ff.val_srst[i] == RTLIL::State::S1) == (v == 1))
						setc(ff.sig_q[i], v, add(c(ff.sig_srst[0], ff.pol_srst ? 1 : 0), 1));
					if (ff.has_arst && (ff.val_arst[i] == RTLIL::State::S1) == (v == 1))
						setc(ff.sig_q[i], v, add(c(ff.sig_arst[0], ff.pol_arst ? 1 : 0), 1));
				}
			return;
		}
		if (!cell->hasPort(ID::Y)) {
			// An instance or a memory: what comes out of it is taken as an
			// input of the module (the measure is local).
			for (auto &conn : cell->connections())
				if (cell->output(conn.first))
					for (auto bit : conn.second)
						for (int v = 0; v < 2; v++)
							setc(bit, v, 1);
			return;
		}
		RTLIL::SigSpec y = cell->getPort(ID::Y);
		int width = y.size();
		auto rest = [&](int from) {
			for (int i = from; i < width; i++)
				setc(y[i], 0, 1);
		};
		if (type.in(ID($not), ID($pos), ID($buf), ID($tribuf))) {
			RTLIL::SigSpec a = Analysis::operand(cell, ID::A, ID::A_SIGNED, width);
			for (int i = 0; i < width; i++)
				for (int v = 0; v < 2; v++)
					setc(y[i], v, add(c(a[i], type == ID($not) ? 1 - v : v), 1));
		} else if (type.in(ID($and), ID($or), ID($xor), ID($xnor))) {
			RTLIL::SigSpec a = Analysis::operand(cell, ID::A, ID::A_SIGNED, width), b = Analysis::operand(cell, ID::B, ID::B_SIGNED, width);
			for (int i = 0; i < width; i++)
				for (int v = 0; v < 2; v++) {
					uint32_t cost;
					if (type == ID($and))
						cost = v ? add(c(a[i], 1), c(b[i], 1)) : std::min(c(a[i], 0), c(b[i], 0));
					else if (type == ID($or))
						cost = v ? std::min(c(a[i], 1), c(b[i], 1)) : add(c(a[i], 0), c(b[i], 0));
					else
						cost = x(a[i], b[i], type == ID($xor) ? v : 1 - v);
					setc(y[i], v, add(cost, 1));
				}
		} else if (type.in(ID($reduce_and), ID($reduce_or), ID($reduce_bool), ID($logic_not))) {
			RTLIL::SigSpec a = cell->getPort(ID::A);
			bool is_and = type == ID($reduce_and), inverted = type == ID($logic_not);
			uint32_t at1 = is_and ? all(a, 1) : one(a, 1), at0 = is_and ? one(a, 0) : all(a, 0);
			setc(y[0], inverted ? 0 : 1, add(at1, 1));
			setc(y[0], inverted ? 1 : 0, add(at0, 1));
			rest(1);
		} else if (type.in(ID($reduce_xor), ID($reduce_xnor))) {
			RTLIL::SigSpec a = cell->getPort(ID::A);
			uint32_t even = 0, odd = INF;
			for (auto bit : a) {
				uint32_t e = std::min(add(even, c(bit, 0)), add(odd, c(bit, 1))), od = std::min(add(even, c(bit, 1)), add(odd, c(bit, 0)));
				even = e;
				odd = od;
			}
			bool inverted = type == ID($reduce_xnor);
			setc(y[0], inverted ? 0 : 1, add(odd, 1));
			setc(y[0], inverted ? 1 : 0, add(even, 1));
			rest(1);
		} else if (type.in(ID($logic_and), ID($logic_or))) {
			RTLIL::SigSpec a = cell->getPort(ID::A), b = cell->getPort(ID::B);
			uint32_t a1 = one(a, 1), a0 = all(a, 0), b1 = one(b, 1), b0 = all(b, 0);
			setc(y[0], 1, add(type == ID($logic_and) ? add(a1, b1) : std::min(a1, b1), 1));
			setc(y[0], 0, add(type == ID($logic_and) ? std::min(a0, b0) : add(a0, b0), 1));
			rest(1);
		} else if (type.in(ID($eq), ID($ne), ID($eqx), ID($nex))) {
			int n = std::max(cell->getPort(ID::A).size(), cell->getPort(ID::B).size());
			RTLIL::SigSpec a = Analysis::operand(cell, ID::A, ID::A_SIGNED, n), b = Analysis::operand(cell, ID::B, ID::B_SIGNED, n);
			uint32_t same = 0, differ = INF;
			for (int i = 0; i < n; i++) {
				same = add(same, x(a[i], b[i], 0));
				differ = std::min(differ, x(a[i], b[i], 1));
			}
			bool is_eq = type.in(ID($eq), ID($eqx));
			setc(y[0], is_eq ? 1 : 0, add(same, 1));
			setc(y[0], is_eq ? 0 : 1, add(differ, 1));
			rest(1);
		} else if (type.in(ID($add), ID($sub))) {
			RTLIL::SigSpec a = Analysis::operand(cell, ID::A, ID::A_SIGNED, width), b = Analysis::operand(cell, ID::B, ID::B_SIGNED, width);
			bool sub = type == ID($sub);
			uint32_t carry[2] = {sub ? INF : 0u, sub ? 0u : INF};
			for (int i = 0; i < width; i++) {
				uint32_t a0 = c(a[i], 0), a1 = c(a[i], 1), b0 = c(b[i], sub ? 1 : 0), b1 = c(b[i], sub ? 0 : 1);
				uint32_t x1 = std::min(add(a1, b0), add(a0, b1)), x0 = std::min(add(a0, b0), add(a1, b1));
				setc(y[i], 1, add(std::min(add(x1, carry[0]), add(x0, carry[1])), 1));
				setc(y[i], 0, add(std::min(add(x0, carry[0]), add(x1, carry[1])), 1));
				uint32_t c1 = std::min(add(a1, b1), add(x1, carry[1])), c0 = std::min(add(a0, b0), add(x0, carry[0]));
				carry[0] = c0;
				carry[1] = c1;
			}
		} else if (type == ID($mux)) {
			RTLIL::SigSpec a = cell->getPort(ID::A), b = cell->getPort(ID::B);
			RTLIL::SigBit sel = cell->getPort(ID::S)[0];
			for (int i = 0; i < width; i++)
				for (int v = 0; v < 2; v++)
					setc(y[i], v, add(std::min(add(c(a[i], v), c(sel, 0)), add(c(b[i], v), c(sel, 1))), 1));
		} else if (type == ID($pmux)) {
			RTLIL::SigSpec a = cell->getPort(ID::A), b = cell->getPort(ID::B), s = cell->getPort(ID::S);
			uint32_t none = all(s, 0);
			for (int i = 0; i < width; i++)
				for (int v = 0; v < 2; v++) {
					uint32_t best = add(c(a[i], v), none);
					for (int k = 0; k < s.size(); k++)
						best = std::min(best, add(c(b[k * width + i], v), c(s[k], 1)));
					setc(y[i], v, add(best, 1));
				}
		} else if (type.in(ID($shl), ID($shr), ID($sshl), ID($sshr), ID($shift), ID($shiftx))) {
			RTLIL::SigSpec a = cell->getPort(ID::A), b = cell->getPort(ID::B);
			if (b.is_fully_const() && b.size() <= 30) {
				int amount = b.as_int(type.in(ID($shift), ID($shiftx)) && cell->getParam(ID::B_SIGNED).as_bool());
				if (type.in(ID($shl), ID($sshl)))
					amount = -amount;
				for (int i = 0; i < width; i++) {
					int from = i + amount;
					for (int v = 0; v < 2; v++)
						setc(y[i], v, from >= 0 && from < a.size() ? add(c(a[from], v), 1) : v == 0 ? 1 : INF);
				}
			} else {
				uint32_t amount = 0;
				for (auto bit : b)
					amount = add(amount, either(bit));
				// one walk of the operand, not one per output bit: a
				// 224-bit select out of a 57344-bit table (hdmi's
				// packet_picker) took 36 s
				const uint32_t some[2] = {add(add(one(a, 0), amount), 1), add(add(one(a, 1), amount), 1)};
				for (int i = 0; i < width; i++)
					for (int v = 0; v < 2; v++)
						setc(y[i], v, some[v]);
			}
		} else {
			// Comparisons, multipliers ...: every input bit has to be chosen.
			uint32_t cost = add(all_inputs(cell), 1);
			for (int i = 0; i < width; i++)
				for (int v = 0; v < 2; v++)
					setc(y[i], v, cost);
		}
	}

	void backward(RTLIL::Cell *cell)
	{
		const RTLIL::IdString &type = cell->type;
		if (cell->is_builtin_ff()) {
			FfData ff(nullptr, cell);
			uint32_t load = 1;
			if (ff.has_ce)
				load = add(load, c(ff.sig_ce[0], ff.pol_ce ? 1 : 0));
			uint32_t best = min_obs(ff.sig_q);
			for (int i = 0; i < ff.width; i++) {
				if (ff.has_clk)
					see(ff.sig_d[i], add(o(ff.sig_q[i]), load));
				if (ff.has_aload)
					see(ff.sig_ad[i], add(o(ff.sig_q[i]), 1));
			}
			for (auto *sig : {&ff.sig_ce, &ff.sig_srst, &ff.sig_arst, &ff.sig_aload})
				for (auto bit : *sig)
					see(bit, add(best, 1));
			return;
		}
		if (!cell->hasPort(ID::Y)) {
			for (auto &conn : cell->connections())
				if (!cell->output(conn.first))
					for (auto bit : conn.second)
						see(bit, 0);
			return;
		}
		RTLIL::SigSpec y = cell->getPort(ID::Y);
		int width = y.size();
		if (type.in(ID($not), ID($pos), ID($buf), ID($tribuf))) {
			RTLIL::SigSpec a = cell->getPort(ID::A);
			for (int i = 0; i < std::min(width, a.size()); i++)
				see(a[i], add(o(y[i]), 1));
		} else if (type.in(ID($and), ID($or), ID($xor), ID($xnor))) {
			RTLIL::SigSpec a = Analysis::operand(cell, ID::A, ID::A_SIGNED, width), b = Analysis::operand(cell, ID::B, ID::B_SIGNED, width);
			for (int i = 0; i < width; i++) {
				auto other = [&](RTLIL::SigBit bit) { return type == ID($and) ? c(bit, 1) : type == ID($or) ? c(bit, 0) : either(bit); };
				see(a[i], add(add(o(y[i]), other(b[i])), 1));
				see(b[i], add(add(o(y[i]), other(a[i])), 1));
			}
		} else if (type.in(ID($reduce_and), ID($reduce_or), ID($reduce_bool), ID($logic_not), ID($reduce_xor), ID($reduce_xnor))) {
			RTLIL::SigSpec a = cell->getPort(ID::A);
			auto cost = [&](RTLIL::SigBit bit) {
				return type == ID($reduce_and) ? c(bit, 1) : type.in(ID($reduce_xor), ID($reduce_xnor)) ? either(bit) : c(bit, 0);
			};
			Sum sum;
			for (auto bit : a)
				sum.term(cost(bit));
			for (int i = 0; i < a.size(); i++)
				see(a[i], add(add(o(y[0]), sum.without(cost(a[i]))), 1));
		} else if (type.in(ID($logic_and), ID($logic_or))) {
			RTLIL::SigSpec a = cell->getPort(ID::A), b = cell->getPort(ID::B);
			auto side = [&](const RTLIL::SigSpec &sig, const RTLIL::SigSpec &other) {
				uint32_t open = type == ID($logic_and) ? one(other, 1) : all(other, 0);
				Sum sum;
				for (auto bit : sig)
					sum.term(c(bit, 0));
				for (int i = 0; i < sig.size(); i++)
					see(sig[i], add(add(o(y[0]), add(sum.without(c(sig[i], 0)), open)), 1));
			};
			side(a, b);
			side(b, a);
		} else if (type.in(ID($eq), ID($ne), ID($eqx), ID($nex))) {
			int n = std::max(cell->getPort(ID::A).size(), cell->getPort(ID::B).size());
			RTLIL::SigSpec a = Analysis::operand(cell, ID::A, ID::A_SIGNED, n), b = Analysis::operand(cell, ID::B, ID::B_SIGNED, n);
			Sum sum;
			for (int i = 0; i < n; i++)
				sum.term(x(a[i], b[i], 0));
			for (int i = 0; i < n; i++) {
				uint32_t others = sum.without(x(a[i], b[i], 0));
				see(a[i], add(add(o(y[0]), add(others, either(b[i]))), 1));
				see(b[i], add(add(o(y[0]), add(others, either(a[i]))), 1));
			}
		} else if (type.in(ID($add), ID($sub))) {
			RTLIL::SigSpec a = Analysis::operand(cell, ID::A, ID::A_SIGNED, width), b = Analysis::operand(cell, ID::B, ID::B_SIGNED, width);
			for (int i = 0; i < width; i++) {
				see(a[i], add(add(o(y[i]), either(b[i])), 1));
				see(b[i], add(add(o(y[i]), either(a[i])), 1));
			}
		} else if (type == ID($mux)) {
			RTLIL::SigSpec a = cell->getPort(ID::A), b = cell->getPort(ID::B);
			RTLIL::SigBit sel = cell->getPort(ID::S)[0];
			uint32_t through = INF;
			for (int i = 0; i < width; i++) {
				see(a[i], add(add(o(y[i]), c(sel, 0)), 1));
				see(b[i], add(add(o(y[i]), c(sel, 1)), 1));
				through = std::min(through, add(o(y[i]), x(a[i], b[i], 1)));
			}
			see(sel, add(through, 1));
		} else if (type == ID($pmux)) {
			RTLIL::SigSpec a = cell->getPort(ID::A), b = cell->getPort(ID::B), s = cell->getPort(ID::S);
			uint32_t none = all(s, 0);
			for (int k = 0; k < s.size(); k++) {
				uint32_t through = INF;
				for (int i = 0; i < width; i++) {
					see(b[k * width + i], add(add(o(y[i]), c(s[k], 1)), 1));
					through = std::min(through, add(o(y[i]), x(a[i], b[k * width + i], 1)));
				}
				see(s[k], add(through, 1));
			}
			for (int i = 0; i < width; i++)
				see(a[i], add(add(o(y[i]), none), 1));
		} else if (type.in(ID($shl), ID($shr), ID($sshl), ID($sshr), ID($shift), ID($shiftx)) && cell->getPort(ID::B).is_fully_const() &&
			   cell->getPort(ID::B).size() <= 30) {
			RTLIL::SigSpec a = cell->getPort(ID::A), b = cell->getPort(ID::B);
			int amount = b.as_int(type.in(ID($shift), ID($shiftx)) && cell->getParam(ID::B_SIGNED).as_bool());
			if (type.in(ID($shl), ID($sshl)))
				amount = -amount;
			for (int i = 0; i < width; i++)
				if (i + amount >= 0 && i + amount < a.size())
					see(a[i + amount], add(o(y[i]), 1));
		} else {
			uint32_t best = min_obs(y), total = all_inputs(cell);
			bool opaque = !yosys_celltypes.cell_evaluable(type);
			for (auto &conn : cell->connections())
				if (conn.first != ID::Y && !cell->output(conn.first))
					for (auto bit : conn.second) {
						uint32_t own = either(bit);
						see(bit, opaque ? 0 : add(add(best, total >= INF || own >= INF ? total : total - own), 1));
					}
		}
	}

	// A branch is taken: the least number of signals to set for it.
	uint32_t hit(const RTLIL::SigSpec &signal, const RTLIL::SigSpec &compare)
	{
		uint32_t sum = 0;
		for (int i = 0; i < std::min(signal.size(), compare.size()); i++) {
			RTLIL::SigBit k = compare[i];
			if (k.wire == nullptr && (k.data == RTLIL::State::S0 || k.data == RTLIL::State::S1))
				sum = add(sum, c(signal[i], k.data == RTLIL::State::S1 ? 1 : 0));
			else if (k.wire != nullptr)
				sum = add(sum, x(signal[i], k, 0));
		}
		return sum;
	}
	uint32_t miss(const RTLIL::SigSpec &signal, const RTLIL::SigSpec &compare)
	{
		uint32_t best = INF;
		for (int i = 0; i < std::min(signal.size(), compare.size()); i++) {
			RTLIL::SigBit k = compare[i];
			if (k.wire == nullptr && (k.data == RTLIL::State::S0 || k.data == RTLIL::State::S1))
				best = std::min(best, c(signal[i], k.data == RTLIL::State::S1 ? 0 : 1));
			else if (k.wire != nullptr)
				best = std::min(best, x(signal[i], k, 1));
		}
		return best;
	}
	template <typename Leaf, typename Cond>
	void walk(const RTLIL::CaseRule *rule, uint32_t path, const Leaf &leaf, const Cond &cond)
	{
		for (auto &action : rule->actions)
			leaf(action.first, action.second, path);
		for (auto sw : rule->switches) {
			uint32_t earlier = 0; // none of the cases before
			for (auto cs : sw->cases) {
				uint32_t here = cs->compare.empty() ? 0 : INF, away = 0;
				for (auto &compare : cs->compare) {
					here = std::min(here, hit(sw->signal, compare));
					away = add(away, miss(sw->signal, compare));
				}
				walk(cs, add(path, cs->compare.empty() ? earlier : here), leaf, cond);
				earlier = add(earlier, away);
			}
			cond(sw, path);
		}
	}
	void forward(const RTLIL::CaseRule *body, RTLIL::Process *proc)
	{
		walk(
			body, 0,
			[&](const RTLIL::SigSpec &lhs, const RTLIL::SigSpec &rhs, uint32_t path) {
				for (int i = 0; i < std::min(lhs.size(), rhs.size()); i++)
					for (int v = 0; v < 2; v++)
						setc(lhs[i], v, add(add(c(rhs[i], v), path), 1));
			},
			[](const RTLIL::SwitchRule *, uint32_t) {});
		for (auto sync : proc->syncs)
			for (auto &action : sync->actions)
				for (int i = 0; i < std::min(action.first.size(), action.second.size()); i++)
					for (int v = 0; v < 2; v++)
						setc(action.first[i], v, add(c(action.second[i], v), 1));
	}
	// The walk of `walk`, for observability: a condition is seen through what
	// is assigned below it.  `assigned` lists those bits for the whole
	// process, used as a stack: a switch looks at what its cases added.
	// (Going through the cases again for each switch made a deep process
	// cost its depth times its size.)
	// Last statement first, as in Analysis::backward_case.
	void backward_case(const RTLIL::CaseRule *rule, uint32_t path, std::vector<int> &assigned)
	{
		for (auto sw_it = rule->switches.rbegin(); sw_it != rule->switches.rend(); ++sw_it) {
			auto sw = *sw_it;
			size_t below = assigned.size();
			uint32_t earlier = 0; // none of the cases before
			std::vector<uint32_t> paths;
			for (auto cs : sw->cases) {
				uint32_t here = cs->compare.empty() ? 0 : INF, away = 0;
				for (auto &compare : cs->compare) {
					here = std::min(here, hit(sw->signal, compare));
					away = add(away, miss(sw->signal, compare));
				}
				paths.push_back(add(path, cs->compare.empty() ? earlier : here));
				earlier = add(earlier, away);
			}
			for (size_t k = sw->cases.size(); k-- > 0;)
				backward_case(sw->cases[k], paths[k], assigned);
			uint32_t best = INF;
			for (size_t i = below; i < assigned.size(); i++)
				best = std::min(best, co[assigned[i]]);
			for (auto bit : sw->signal)
				see(bit, add(add(best, path), 1));
		}
		for (auto it = rule->actions.rbegin(); it != rule->actions.rend(); ++it) {
			const RTLIL::SigSpec &lhs = it->first, &rhs = it->second;
			for (int i = 0; i < std::min(lhs.size(), rhs.size()); i++)
				see(rhs[i], add(add(o(lhs[i]), path), 1));
			for (auto bit : lhs) {
				int n = id(bit);
				if (n >= 0)
					assigned.push_back(n);
			}
		}
	}
	void backward(const RTLIL::CaseRule *body, RTLIL::Process *proc)
	{
		for (auto sync : proc->syncs) {
			for (auto &action : sync->actions)
				for (int i = 0; i < std::min(action.first.size(), action.second.size()); i++)
					see(action.second[i], add(o(action.first[i]), 1));
			for (auto &memwr : sync->mem_write_actions)
				for (auto *sig : {&memwr.address, &memwr.data, &memwr.enable})
					for (auto bit : *sig)
						see(bit, 0);
		}
		std::vector<int> assigned;
		backward_case(body, 0, assigned);
	}
};

// The cells and the processes of a module in the order the values flow:
// what drives a signal before what reads it.  The measures are fixed points,
// reached by going over the module again and again; in the order the design
// happens to list its cells a value moves one level per round, and a deep
// combinational block (the rounds of a hash, unrolled) takes as many rounds
// as it has levels.  In this order it takes one, plus what the registers
// feed back.  Registers and clocked processes start the order; what is in a
// combinational loop comes last, as listed.
struct Step {
	RTLIL::Cell *cell = nullptr;
	RTLIL::Process *proc = nullptr;
};

void collect_case(const RTLIL::CaseRule *rule, std::vector<RTLIL::SigBit> &reads, std::vector<RTLIL::SigBit> &writes)
{
	for (auto &action : rule->actions) {
		for (auto bit : action.first)
			writes.push_back(bit);
		for (auto bit : action.second)
			reads.push_back(bit);
	}
	for (auto sw : rule->switches) {
		for (auto bit : sw->signal)
			reads.push_back(bit);
		for (auto cs : sw->cases) {
			for (auto &compare : cs->compare)
				for (auto bit : compare)
					reads.push_back(bit);
			collect_case(cs, reads, writes);
		}
	}
}

std::vector<Step> flow_order(const ModuleGraph &graph)
{
	RTLIL::Module *module = graph.module();
	SigMap sigmap(module);
	std::vector<Step> steps;
	for (auto cell : module->cells())
		steps.push_back({cell, nullptr});
	for (auto &it : module->processes)
		steps.push_back({nullptr, it.second});
	size_t n = steps.size();
	std::vector<std::vector<RTLIL::SigBit>> reads(n);
	std::vector<int> driver(graph.num_bits(), -1);
	auto net = [&](RTLIL::SigBit bit) -> int {
		bit = sigmap(bit);
		return bit.wire == nullptr ? -1 : int(graph.bit_id(bit));
	};
	for (size_t i = 0; i < n; i++) {
		std::vector<RTLIL::SigBit> writes;
		bool clocked = false;
		if (steps[i].cell != nullptr) {
			RTLIL::Cell *cell = steps[i].cell;
			clocked = cell->is_builtin_ff() && cell->hasPort(ID::CLK);
			for (auto &conn : cell->connections())
				for (auto bit : conn.second)
					(cell->output(conn.first) ? writes : reads[i]).push_back(bit);
		} else {
			RTLIL::Process *proc = steps[i].proc;
			for (auto sync : proc->syncs)
				if (sync->type != RTLIL::SyncType::STa && sync->type != RTLIL::SyncType::STi)
					clocked = true;
			collect_case(&proc->root_case, reads[i], writes);
		}
		if (clocked)
			reads[i].clear(); // a register: what it gives does not wait for what it takes
		for (auto bit : writes) {
			int b = net(bit);
			if (b >= 0)
				driver[b] = int(i);
		}
	}
	std::vector<std::vector<int>> after(n);
	std::vector<int> waiting(n, 0);
	for (size_t i = 0; i < n; i++) {
		for (auto bit : reads[i]) {
			int b = net(bit);
			int d = b < 0 ? -1 : driver[b];
			if (d >= 0 && d != int(i)) {
				after[d].push_back(int(i));
				waiting[i]++;
			}
		}
		std::vector<RTLIL::SigBit>().swap(reads[i]);
	}
	std::vector<Step> order;
	std::vector<bool> placed(n, false);
	std::vector<int> ready;
	for (size_t i = n; i-- > 0;)
		if (waiting[i] == 0)
			ready.push_back(int(i));
	while (!ready.empty()) {
		int i = ready.back();
		ready.pop_back();
		placed[i] = true;
		order.push_back(steps[i]);
		for (int next : after[i])
			if (--waiting[next] == 0)
				ready.push_back(next);
	}
	for (size_t i = 0; i < n; i++)
		if (!placed[i])
			order.push_back(steps[i]);
	return order;
}

struct TestabilityCheck : Check {
	std::vector<Rule> rules() const override
	{
		return {{"testability", "the least controllable and the least observable signals of a module (only with -rule testability)"}};
	}

	void run(const CheckContext &context, const ModuleGraph &graph, Reporter &reporter) const override
	{
		if (!context.enabled.count("testability"))
			return;
		RTLIL::Module *module = graph.module();
		Analysis an(graph);
		// The inputs are random and stay so; the outputs are observed.
		for (auto wire : module->wires())
			for (int i = 0; i < wire->width; i++) {
				int n = an.id(RTLIL::SigBit(wire, i));
				if (n >= 0 && wire->port_input && !wire->port_output)
					an.fixed[n] = true;
			}
		std::vector<Step> steps = flow_order(graph);
		const int rounds = 40;
		for (int round = 0; round < rounds; round++) {
			an.delta = 0;
			for (auto &step : steps)
				step.cell != nullptr ? an.forward(step.cell) : an.forward(graph, step.proc);
			if (an.delta < 1e-4)
				break;
		}
		for (auto wire : module->wires())
			if (wire->port_output)
				for (int i = 0; i < wire->width; i++)
					an.see(RTLIL::SigBit(wire, i), 1.0);
		for (int round = 0; round < rounds; round++) {
			an.delta = 0;
			for (auto it = steps.rbegin(); it != steps.rend(); ++it)
				it->cell != nullptr ? an.backward(it->cell) : an.backward(graph, it->proc);
			if (an.delta < 1e-4)
				break;
		}

		// The same on SCOAP's counts: to a fixed point, the costs only go down.
		Scoap sc(graph);
		for (auto wire : module->wires())
			for (int i = 0; i < wire->width; i++) {
				RTLIL::SigBit bit(wire, i);
				sc.id(bit);
				if (wire->port_input && !wire->port_output) {
					sc.setc(bit, 0, 1);
					sc.setc(bit, 1, 1);
				}
			}
		// A process with its reset branch: it is how a register gets its first value.
		for (int round = 0; round < 200; round++) {
			sc.changed = false;
			for (auto &step : steps)
				step.cell != nullptr ? sc.forward(step.cell) : sc.forward(&step.proc->root_case, step.proc);
			if (!sc.changed)
				break;
		}
		for (auto wire : module->wires())
			if (wire->port_output)
				for (int i = 0; i < wire->width; i++)
					sc.see(RTLIL::SigBit(wire, i), 0);
		for (int round = 0; round < 200; round++) {
			sc.changed = false;
			for (auto it = steps.rbegin(); it != steps.rend(); ++it)
				it->cell != nullptr ? sc.backward(it->cell) : sc.backward(&it->proc->root_case, it->proc);
			if (!sc.changed)
				break;
		}
		bool by_scoap = context.options.testability_scoap;

		// The lowest bit of every signal the designer wrote.
		struct Point {
			double value;
			RTLIL::Wire *wire;
			int bit;
			double p;
		};
		std::vector<Point> control, observe;
		for (auto wire : graph.wires()) {
			if (!wire->name.isPublic() || wire->name.unescape().find("$func$") != std::string::npos)
				continue;
			Point c{2.0, wire, 0, 0.5}, ob{2.0, wire, 0, 0.5};
			for (int i = 0; i < wire->width; i++) {
				RTLIL::SigBit bit(wire, i);
				double pr = an.p(bit), h = entropy(pr), seen = an.o(bit);
				uint32_t c0 = sc.c(bit, 0), c1 = sc.c(bit, 1), so = sc.o(bit);
				if (by_scoap) {
					// Ranked by the counts: the more signals to set, the
					// lower.  (1 / count keeps "lowest first".)
					h = c0 >= Scoap::INF || c1 >= Scoap::INF ? 0.0 : 1.0 / std::max(c0, c1);
					seen = so >= Scoap::INF ? 0.0 : 1.0 / (1.0 + so);
				}
				// A constant, and a bit nothing observes: other rules.
				if (pr > 0.0 && pr < 1.0 && h > 0.0 && h < c.value)
					c = Point{h, wire, i, pr};
				if (seen > 0.0 && seen < ob.value)
					ob = Point{seen, wire, i, pr};
			}
			bool input = wire->port_input && !wire->port_output;
			if (c.value < (by_scoap ? 0.4 : 0.9995) && !input)
				control.push_back(c);
			if (ob.value < (by_scoap ? 0.4 : 0.9995) && !wire->port_output)
				observe.push_back(ob);
		}
		auto lowest = [](std::vector<Point> &points, int keep) {
			std::sort(points.begin(), points.end(), [](const Point &a, const Point &b) {
				// Rounded as printed, so that the order does not hang on
				// the last bits of a floating-point sum.
				double va = atof(stringf("%.2g", a.value).c_str()), vb = atof(stringf("%.2g", b.value).c_str());
				if (va != vb)
					return va < vb;
				return a.wire->name.unescape() < b.wire->name.unescape();
			});
			if (int(points.size()) > keep)
				points.resize(keep);
		};
		int keep = std::max(1, context.options.testability_points);
		lowest(control, keep);
		lowest(observe, keep);
		auto count = [](uint32_t v) { return v >= Scoap::INF ? std::string("inf") : std::to_string(v); };
		for (auto &pt : control) {
			RTLIL::SigBit bit(pt.wire, pt.bit);
			double pr = an.p(bit);
			Finding f{"testability", "controllability", module, pt.wire, pt.bit, pt.bit, "", {}, "", 1, 1};
			if (by_scoap)
				f.text = stringf("controllability (SCOAP): %s signals to set for a 0, %s for a 1 (entropy measure %.2g); one of the %d "
						 "least controllable signals of the module",
						 count(sc.c(bit, 0)), count(sc.c(bit, 1)), entropy(pr), keep);
			else
				f.text = stringf("controllability %.2g: with random inputs it is 1 with probability %.2g, so random patterns %s "
						 "(SCOAP: %s signals to set for a 0, %s for a 1); one of the %d least controllable signals of the module",
						 entropy(pr), pr, pr < 0.5 ? "rarely set it" : "rarely clear it", count(sc.c(bit, 0)), count(sc.c(bit, 1)),
						 keep);
			reporter.report(std::move(f));
		}
		for (auto &pt : observe) {
			RTLIL::SigBit bit(pt.wire, pt.bit);
			Finding f{"testability", "observability", module, pt.wire, pt.bit, pt.bit, "", {}, "", 1, 1};
			if (by_scoap)
				f.text = stringf("observability (SCOAP): %s signals to set for a change of it to show at an output (entropy measure "
						 "%.2g); one of the %d least observable signals of the module",
						 count(sc.o(bit)), an.o(bit), keep);
			else
				f.text = stringf("observability %.2g: that is the share of its changes that reach an output of the module along the "
						 "best path (SCOAP: %s signals to set for one to show); one of the %d least observable signals of the module",
						 an.o(bit), count(sc.o(bit)), keep);
			reporter.report(std::move(f));
		}
	}
};

} // namespace

ModuleTestability module_testability(const ModuleGraph &graph)
{
	RTLIL::Module *module = graph.module();
	Analysis an(graph);
	for (auto wire : module->wires())
		for (int i = 0; i < wire->width; i++) {
			int n = an.id(RTLIL::SigBit(wire, i));
			if (n >= 0 && wire->port_input && !wire->port_output)
				an.fixed[n] = true;
		}
	std::vector<Step> steps = flow_order(graph);
	for (int round = 0; round < 40; round++) {
		an.delta = 0;
		for (auto &step : steps)
			step.cell != nullptr ? an.forward(step.cell) : an.forward(graph, step.proc);
		if (an.delta < 1e-4)
			break;
	}
	for (auto wire : module->wires())
		if (wire->port_output)
			for (int i = 0; i < wire->width; i++)
				an.see(RTLIL::SigBit(wire, i), 1.0);
	for (int round = 0; round < 40; round++) {
		an.delta = 0;
		for (auto it = steps.rbegin(); it != steps.rend(); ++it)
			it->cell != nullptr ? an.backward(it->cell) : an.backward(graph, it->proc);
		if (an.delta < 1e-4)
			break;
	}
	ModuleTestability result;
	double control = 0, observe = 0;
	size_t nc = 0, no = 0;
	for (auto wire : graph.wires()) {
		if (!wire->name.isPublic() || wire->name.unescape().find("$func$") != std::string::npos)
			continue;
		for (int i = 0; i < wire->width; i++) {
			RTLIL::SigBit bit(wire, i);
			double pr = an.p(bit), seen = an.o(bit);
			if (!(wire->port_input && !wire->port_output) && pr > 0.0 && pr < 1.0) {
				control += entropy(pr);
				nc++;
			}
			if (!wire->port_output && seen > 0.0) {
				observe += seen;
				no++;
			}
		}
	}
	if (nc > 0)
		result.controllability = control / double(nc);
	if (no > 0)
		result.observability = observe / double(no);
	result.bits = std::max(nc, no);
	return result;
}

std::unique_ptr<Check> make_testability_check() { return std::make_unique<TestabilityCheck>(); }

} // namespace checkrtl
YOSYS_NAMESPACE_END
