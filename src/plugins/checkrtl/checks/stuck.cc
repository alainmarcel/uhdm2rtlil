// checkrtl rule `stuck`: registers that cannot change.
//
// A flip-flop is there to hold a value that changes.  One that only ever
// receives a single constant, or only its own output, is a constant written
// the expensive way, and usually a mistake: a reset value that was meant to
// be overwritten, an enable tied off, an assignment that was forgotten.
//
//   constant  every assignment to the register (reset included) gives it the
//             same constant, and its initial value, if it has one, is that
//             constant too.
//   hold      the register is only ever assigned its own value: it keeps
//             whatever it starts with.
//
// A register that is assigned two different constants (a flag that is set
// and cleared) changes, and is not reported.  The analysis is local to the
// process or flip-flop cell: a register fed by a signal that happens to be
// constant elsewhere in the design is not found.  Only registers that can
// reach something observable are reported (liveness.h).

#include <map>
#include <set>

#include "../check.h"
#include "kernel/ff.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

namespace {

enum { Zero = 1, One = 2, Hold = 4, Other = 8 };

struct StuckCheck : Check {
	std::vector<Rule> rules() const override { return {{"stuck", "a register that only ever gets one constant, or its own value"}}; }

	static void collect(const RTLIL::CaseRule &rule, std::map<RTLIL::SigBit, std::vector<RTLIL::SigBit>> &assigned)
	{
		for (auto &action : rule.actions) {
			int width = std::min(action.first.size(), action.second.size());
			for (int k = 0; k < width; k++)
				assigned[action.first[k]].push_back(action.second[k]);
		}
		for (auto sw : rule.switches)
			for (auto cs : sw->cases)
				collect(*cs, assigned);
	}

	// The values that can end up in `bit`, a bit assigned by the process.
	static int values(const std::map<RTLIL::SigBit, std::vector<RTLIL::SigBit>> &assigned, const RTLIL::SigBit &bit, const RTLIL::SigBit &q,
			  std::set<RTLIL::SigBit> &seen)
	{
		if (bit.wire == nullptr)
			return bit.data == RTLIL::State::S0 ? Zero : bit.data == RTLIL::State::S1 ? One : 0; // x: any
		if (bit == q)
			return Hold;
		auto it = assigned.find(bit);
		if (it == assigned.end())
			return Other;
		if (!seen.insert(bit).second)
			return 0;
		int result = 0;
		for (auto &src : it->second)
			result |= values(assigned, src, q, seen);
		return result;
	}

	void run(const CheckContext &context, const ModuleGraph &graph, Reporter &reporter) const override
	{
		if (!context.enabled.count("stuck"))
			return;
		// What each register bit can receive.
		std::map<RTLIL::SigBit, int> reg_values;
		for (auto &it : graph.module()->processes) {
			RTLIL::Process *proc = it.second;
			if (!process_timing(graph, proc).clocked)
				continue;
			std::map<RTLIL::SigBit, std::vector<RTLIL::SigBit>> assigned;
			collect(proc->root_case, assigned);
			for (auto sync : proc->syncs) {
				if (sync->type != RTLIL::SyncType::STp && sync->type != RTLIL::SyncType::STn && sync->type != RTLIL::SyncType::STe)
					continue;
				for (auto &action : sync->actions) {
					int width = std::min(action.first.size(), action.second.size());
					for (int k = 0; k < width; k++) {
						std::set<RTLIL::SigBit> seen;
						if (action.first[k].wire != nullptr)
							reg_values[action.first[k]] |= values(assigned, action.second[k], action.first[k], seen);
					}
				}
			}
		}
		for (auto cell : graph.module()->cells()) {
			if (!cell->is_builtin_ff())
				continue;
			FfData ff(nullptr, cell);
			if (!ff.has_clk)
				continue;
			for (int k = 0; k < ff.width; k++) {
				RTLIL::SigBit q = ff.sig_q[k];
				if (q.wire == nullptr)
					continue;
				auto constant = [](RTLIL::State s) { return s == RTLIL::State::S0 ? Zero : s == RTLIL::State::S1 ? One : 0; };
				RTLIL::SigBit d = ff.sig_d[k];
				int v = d.wire == nullptr ? constant(d.data) : d == q ? Hold : Other;
				if (ff.has_arst)
					v |= constant(ff.val_arst[k]);
				if (ff.has_srst)
					v |= constant(ff.val_srst[k]);
				if (ff.has_aload || ff.has_sr)
					v |= Other;
				reg_values[q] |= v;
			}
		}

		for (auto wire : graph.wires()) {
			if (!wire->name.isPublic())
				continue;
			BitId base = graph.wire_base(wire);
			RTLIL::Const init;
			auto init_it = wire->attributes.find(ID::init);
			if (init_it != wire->attributes.end())
				init = init_it->second;
			// 0: fine; 1: stuck at 0; 2: stuck at 1; 3: holds
			auto kind_of = [&](int i) {
				auto it = reg_values.find(RTLIL::SigBit(wire, i));
				if (it == reg_values.end() || (it->second & Other))
					return 0;
				if (!context.liveness.is_live(graph, base + i) && !context.options.report_all)
					return 0;
				int v = it->second & (Zero | One);
				if (i < init.size())
					v |= init[i] == RTLIL::State::S0 ? Zero : init[i] == RTLIL::State::S1 ? One : 0;
				if (v == (Zero | One))
					return 0;
				if ((it->second & (Zero | One)) == 0)
					return 3;
				return v == One ? 2 : 1;
			};
			struct Ranges {
				std::vector<std::pair<int, int>> list;
				int bits = 0;
			};
			std::map<bool, Ranges> by_kind; // true: hold
			std::string value;              // of the constant bits, msb first
			for (int lo = 0; lo < wire->width;) {
				int kind = kind_of(lo), hi = lo;
				while (hi + 1 < wire->width && (kind_of(hi + 1) == 3) == (kind == 3) && (kind_of(hi + 1) != 0) == (kind != 0))
					hi++;
				if (kind != 0) {
					by_kind[kind == 3].list.push_back({lo, hi});
					by_kind[kind == 3].bits += hi - lo + 1;
					if (kind != 3)
						for (int i = lo; i <= hi; i++)
							value.insert(value.begin(), kind_of(i) == 2 ? '1' : '0');
				}
				lo = hi + 1;
			}
			for (auto &it : by_kind) {
				const Ranges &ranges = it.second;
				std::string how;
				if (it.first)
					how = "the register is only ever assigned its own value";
				else if (value.size() <= 16)
					how = stringf("the register only ever gets the constant %d'b%s", int(value.size()), value);
				else
					how = "the register only ever gets one constant";
				Finding f{"stuck", it.first ? "hold" : "constant", graph.module(), wire, ranges.list.front().first, ranges.list.back().second, how, {}, "", 1, ranges.bits};
				if (ranges.list.size() > 1) {
					std::string where;
					for (size_t i = 0; i < ranges.list.size() && i < 4; i++)
						where += (where.empty() ? "" : ", ") + wire_range_str(wire, ranges.list[i].first, ranges.list[i].second);
					if (ranges.list.size() > 4)
						where += ", ...";
					f.text = stringf("%s, for %d bits in %d places: %s", how, ranges.bits, int(ranges.list.size()), where);
				}
				reporter.report(std::move(f));
			}
		}
	}
};

} // namespace

std::unique_ptr<Check> make_stuck_check() { return std::make_unique<StuckCheck>(); }

} // namespace checkrtl
YOSYS_NAMESPACE_END
