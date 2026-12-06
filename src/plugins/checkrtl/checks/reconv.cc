// checkrtl rule `reconv`: reconvergence of synchronized signals.
//
// A synchronizer makes a signal safe to sample, not on time: it settles after
// two or three cycles, and which cycle depends on how the edges fall.  Two
// signals that left one clock domain together, went through two separate
// synchronizers, and are combined again on the other side can therefore
// arrive in different cycles, and the logic that combines them sees a value
// that never existed at the source.
//
// The clock domain analysis remembers what comes out of every legal
// synchronizer (the last flop of a back-to-back chain, or an output of a
// synchronizer module) and carries that identity through combinational logic
// and module ports.  A register that captures a function of two or more
// synchronized signals from the same source domain is a finding.
//
// `cdcbus` is the same problem inside one signal: the bits of a bus go
// through a synchronizer each and are then looked at together (compared,
// decoded, added).  That is only safe when the bus changes one bit at a time,
// which is what a Gray-coded pointer does and what the structure cannot show.
// A bus that is synchronized bit by bit and merely passed on as a bus is not
// reported: nothing has combined its bits yet.

#include <functional>
#include <memory>
#include "kernel/sigtools.h"

#include "../clock_elab.h"

YOSYS_NAMESPACE_BEGIN
namespace checkrtl {

// `a_bus [3]` -> `a_bus`: the signal a synchronized bit belongs to.
std::string synchronized_wire(const std::string &source)
{
	size_t bracket = source.rfind(" [");
	return bracket == std::string::npos ? source : source.substr(0, bracket);
}

// A Gray code is what `(v >> 1) ^ v` computes: each bit is the exclusive or
// of two adjacent bits of one vector, and the top bit is the top bit.  The
// registers of a module that capture exactly that (through an enable or a
// reset, but nothing else) hold a Gray code, on the assumption every Gray
// pointer rests on: that `v` counts.
static std::vector<uint32_t> gray_registers(const ModuleSeq *seq)
{
	std::vector<uint32_t> result;
	RTLIL::Module *module = seq->graph().module();
	std::vector<RTLIL::Cell *> xors;
	for (auto cell : module->cells())
		if (cell->type == ID($xor))
			xors.push_back(cell);
	// A converter in a module of its own (`binary_to_gray`, `bin2gray`,
	// `dec2gray`): what comes out of it is a Gray code.
	std::set<CombNode> gray;
	for (auto cell : module->cells()) {
		RTLIL::Module *child = module->design->module(cell->type);
		if (child == nullptr)
			continue;
		std::string name = cell->type.str();
		size_t params = name.find('\\', 1); // `$paramod\name\P=...`
		if (name.rfind("$paramod", 0) == 0 && params != std::string::npos)
			name = name.substr(params);
		for (auto &c : name)
			c = char(tolower(c));
		size_t at = name.find("gray");
		if (at == std::string::npos)
			at = name.find("grey");
		if (at == std::string::npos || at < 2 || (name.compare(at - 1, 1, "2") != 0 && name.compare(at - 2, 2, "2_") != 0 && (at < 3 || name.compare(at - 3, 3, "to_") != 0)))
			continue;
		for (auto &conn : cell->connections())
			if (cell->output(conn.first))
				for (auto bit : conn.second)
					if (bit.wire != nullptr && seq->net_of(bit) != CombNode(-1))
						gray.insert(seq->net_of(bit));
	}
	if (xors.empty() && gray.empty())
		return result;
	SigMap sigmap(module);
	// `v >> 1` when the frontend kept the shift as a cell.
	dict<RTLIL::SigBit, std::pair<RTLIL::Cell *, int>> shifted;
	for (auto cell : module->cells())
		if (cell->type.in(ID($shr), ID($sshr)) && cell->getPort(ID::B).is_fully_const() && cell->getPort(ID::B).as_const().as_int() == 1) {
			RTLIL::SigSpec y = sigmap(cell->getPort(ID::Y));
			for (int k = 0; k < y.size(); k++)
				shifted[y[k]] = {cell, k};
		}
	// `v` written twice (`((b + 1) >> 1) ^ (b + 1)`) is two cells until an
	// optimisation merges them: two bits are the same value when the same
	// output bit of two cells of one type, with the same parameters, computes
	// them from the same inputs.
	dict<RTLIL::SigBit, std::pair<RTLIL::Cell *, std::pair<RTLIL::IdString, int>>> driver;
	for (auto cell : module->cells())
		if (cell->type.in(ID($add), ID($sub), ID($not), ID($neg), ID($pos), ID($and), ID($or), ID($xor), ID($xnor)))
			for (auto &conn : cell->connections())
				if (cell->output(conn.first)) {
					RTLIL::SigSpec y = sigmap(conn.second);
					for (int k = 0; k < y.size(); k++)
						if (y[k].wire != nullptr)
							driver[y[k]] = {cell, {conn.first, k}};
				}
	std::function<bool(RTLIL::SigBit, RTLIL::SigBit, int)> same = [&](RTLIL::SigBit x, RTLIL::SigBit y, int depth) {
		if (x == y)
			return true;
		auto dx = driver.find(x), dy = driver.find(y);
		if (depth == 0 || dx == driver.end() || dy == driver.end() || dx->second.second != dy->second.second)
			return false;
		RTLIL::Cell *cx = dx->second.first, *cy = dy->second.first;
		if (cx->type != cy->type || cx->parameters != cy->parameters)
			return false;
		for (auto &conn : cx->connections()) {
			if (cx->output(conn.first))
				continue;
			if (!cy->hasPort(conn.first))
				return false;
			RTLIL::SigSpec px = sigmap(conn.second), py = sigmap(cy->getPort(conn.first));
			if (px.size() != py.size())
				return false;
			for (int k = 0; k < px.size(); k++)
				if (!same(px[k], py[k], depth - 1))
					return false;
		}
		return true;
	};
	// Bit `k` of `v >> 1`: bit `k + 1` of `v`, or nothing above it.
	auto is_shift_of = [&](const RTLIL::SigSpec &s, const RTLIL::SigSpec &v) {
		int n = v.size();
		for (int k = 0; k < s.size(); k++) {
			RTLIL::SigBit want = k + 1 < n ? v[k + 1] : RTLIL::SigBit(RTLIL::State::S0);
			if (same(s[k], want, 2))
				continue;
			auto it = shifted.find(s[k]);
			if (it == shifted.end() || it->second.second != k)
				return false;
			RTLIL::SigSpec a = sigmap(it->second.first->getPort(ID::A));
			if (k + 1 < a.size() ? !same(a[k + 1], want, 2) : want != RTLIL::SigBit(RTLIL::State::S0))
				return false;
		}
		return true;
	};
	for (auto cell : xors) {
		RTLIL::SigSpec a = sigmap(cell->getPort(ID::A)), b = sigmap(cell->getPort(ID::B)), y = cell->getPort(ID::Y);
		if (cell->getParam(ID::A_SIGNED).as_bool() || cell->getParam(ID::B_SIGNED).as_bool())
			continue;
		int n = std::max(a.size(), b.size());
		if (n < 2 || y.size() < n)
			continue;
		a.extend_u0(n);
		b.extend_u0(n);
		if (!is_shift_of(a, b) && !is_shift_of(b, a))
			continue;
		for (int k = 0; k < n; k++)
			if (y[k].wire != nullptr)
				gray.insert(seq->net_of(y[k]));
	}
	if (gray.empty())
		return result;
	const CombGraph &cg = seq->comb();
	std::map<CombNode, std::vector<CombNode>> mux_data;
	for (auto cell : module->cells())
		if (cell->type.in(ID($mux), ID($pmux))) {
			RTLIL::SigSpec y = cell->getPort(ID::Y), a = cell->getPort(ID::A), b = cell->getPort(ID::B);
			for (int k = 0; k < y.size(); k++) {
				if (y[k].wire == nullptr)
					continue;
				std::vector<CombNode> &from = mux_data[seq->net_of(y[k])];
				if (a[k].wire != nullptr)
					from.push_back(seq->net_of(a[k]));
				for (int j = k; j < b.size(); j += y.size())
					if (b[j].wire != nullptr)
						from.push_back(seq->net_of(b[j]));
			}
		}
	for (uint32_t r = 0; r < seq->regs().size(); r++) {
		const ModuleSeq::Reg &reg = seq->regs()[r];
		// Every value the register can load is a Gray code: walk back through
		// the copies (the multiplexers of an `if` or `case`, a reset value
		// being a constant with no node), and stop at the register itself
		// (it holds).  Anything computed otherwise disqualifies it.
		CombNode own = CombNode(seq->graph().net(reg.q));
		if (reg.d == CombNode(-1))
			continue;
		std::vector<CombNode> todo{reg.d};
		std::set<CombNode> seen{reg.d};
		bool ok = true, found = false;
		while (ok && !todo.empty()) {
			CombNode cur = todo.back();
			todo.pop_back();
			if (cur == own)
				continue;
			if (gray.count(cur)) {
				found = true;
				continue;
			}
			int copies = 0;
			for (auto &arc : cg.in(cur))
				if (arc.copy) {
					copies++;
					if (seen.insert(arc.to).second)
						todo.push_back(arc.to);
				}
			// A multiplexer cell: its data inputs (a constant has no node).
			auto mux = mux_data.find(cur);
			if (copies == 0 && mux != mux_data.end()) {
				copies = 1;
				for (CombNode from : mux->second)
					if (seen.insert(from).second)
						todo.push_back(from);
			}
			if (copies == 0 || seen.size() > 4096)
				ok = false;
		}
		if (ok && found)
			result.push_back(r);
	}
	return result;
}

static bool is_gray(DesignCdc::Elab &e, const std::string &source)
{
	if (!e.gray_known) {
		e.gray_known = true;
		std::map<const ModuleSeq *, std::vector<uint32_t>> by_module;
		for (uint32_t ci = 0; ci < e.ctx.size(); ci++) {
			const ModuleSeq *seq = e.dc.instances_[ci].seq;
			auto found = by_module.find(seq);
			if (found == by_module.end())
				found = by_module.emplace(seq, gray_registers(seq)).first;
			const ModuleGraph &g = seq->graph();
			// A launching register is named by its bit, or by its wire
			// when every bit of the wire is one.
			std::map<RTLIL::Wire *, int> bits;
			for (uint32_t r : found->second)
				for (BitId bit : g.net_bits(g.net(seq->regs()[r].q))) {
					std::string name = DesignCdc::Elab::bit_name(g.sigbit(bit));
					e.gray_names.insert(e.qualified(ci, name));
					if (++bits[g.sigbit(bit).wire] == g.sigbit(bit).wire->width)
						e.gray_names.insert(e.qualified(ci, synchronized_wire(name)));
				}
		}
	}
	return e.gray_names.count(source) != 0;
}

// The data inputs of the multiplexer cells of a module, per output net.
static std::map<CombNode, std::vector<CombNode>> mux_inputs(const ModuleSeq *seq)
{
	std::map<CombNode, std::vector<CombNode>> mux_data;
	for (auto cell : seq->graph().module()->cells())
		if (cell->type.in(ID($mux), ID($pmux))) {
			RTLIL::SigSpec y = cell->getPort(ID::Y), a = cell->getPort(ID::A), b = cell->getPort(ID::B);
			for (int k = 0; k < y.size(); k++) {
				if (y[k].wire == nullptr)
					continue;
				std::vector<CombNode> &from = mux_data[seq->net_of(y[k])];
				if (a[k].wire != nullptr)
					from.push_back(seq->net_of(a[k]));
				for (int j = k; j < b.size(); j += y.size())
					if (b[j].wire != nullptr)
						from.push_back(seq->net_of(b[j]));
			}
		}
	return mux_data;
}

// True when the register can keep its value: it has an enable, or one of
// the values it loads is its own (through the branches of an `if` or a
// `case`, in a process or as multiplexer cells).  False: it loads something
// else on every cycle of its clock.
static bool keeps_value(const ModuleSeq *seq, const ModuleSeq::Reg &reg, const std::map<CombNode, std::vector<CombNode>> &mux_data)
{
	if (reg.enables > 0 || reg.d == DesignCdc::Elab::none)
		return true;
	const CombGraph &cg = seq->comb();
	CombNode own = CombNode(seq->graph().net(reg.q));
	std::vector<CombNode> todo{reg.d};
	std::set<CombNode> seen{reg.d};
	while (!todo.empty()) {
		CombNode cur = todo.back();
		todo.pop_back();
		if (cur == own)
			return true;
		for (auto &arc : cg.in(cur))
			if (arc.copy && !arc.async && seen.insert(arc.to).second)
				todo.push_back(arc.to);
		auto mux = mux_data.find(cur);
		if (mux != mux_data.end())
			for (CombNode from : mux->second)
				if (seen.insert(from).second)
					todo.push_back(from);
		if (seen.size() > 4096)
			return true; // not known: assume it can
	}
	return false;
}

// The multi-cycle path formulation: data crosses with no synchronizer and is
// loaded when an enable allows it, and the enable was synchronized from the
// clock of the data.  The data has been stable for the time the enable took
// to cross, so the register samples nothing that moves.  The enable may go
// through registers of the capturing clock on the way (an edge detector, the
// state of a small machine).
void qualified_instance(DesignCdc::Elab &e, uint32_t ci, const ElabLaunch &synced)
{
	using Elab = DesignCdc::Elab;
	const ModuleSeq *seq = e.dc.instances_[ci].seq;
	const CombGraph &cg = seq->comb();
	std::unique_ptr<std::map<CombNode, std::vector<CombNode>>> mux_data; // when a crossing is qualified
	for (auto &flop : e.single_flops) {
		if (flop.instance != ci)
			continue;
		const ModuleSeq::Reg &reg = seq->regs()[flop.reg];
		auto enabling = [&](CombNode n) -> const Elab::SyncTag * {
			for (DomainId tag : e.sets[synced.set[n]]) {
				const Elab::SyncTag &t = e.tags[tag];
				if (t.to == flop.to && std::find(flop.from.begin(), flop.from.end(), t.from) != flop.from.end())
					return &t;
			}
			return nullptr;
		};
		// The conditions of what the register captures: everything that
		// reaches it and is not the value copied.
		std::vector<std::pair<CombNode, int>> todo;
		std::set<CombNode> seen;
		CombNode own = CombNode(seq->graph().net(reg.q));
		auto conditions_of = [&](CombNode start, int hops) {
			CombNode cur = start;
			for (int steps = 0; steps < 256 && cur != Elab::none; steps++) {
				CombNode next = Elab::none;
				for (auto &arc : cg.in(cur)) {
					if (std::find(reg.async.begin(), reg.async.end(), arc.to) != reg.async.end())
						continue;
					if (!arc.copy)
						todo.push_back({arc.to, hops});
					else if (arc.to != own)
						next = arc.to;
				}
				cur = next;
			}
		};
		if (flop.logic) {
			// Only what decides that the register loads: further back,
			// conditions and data cannot be told apart.
			bool holds = false;
			for (CombNode n : e.load_conditions(seq, reg, flop.skip, holds))
				todo.push_back({n, 0});
		} else
			conditions_of(reg.d, 0);
		for (CombNode control : reg.controls)
			if (control != Elab::none)
				todo.push_back({control, 0});
		const Elab::SyncTag *found = nullptr;
		while (found == nullptr && !todo.empty()) {
			auto [n, hops] = todo.back();
			todo.pop_back();
			if (!seen.insert(n).second)
				continue;
			if ((found = enabling(n)) != nullptr)
				break;
			// Back through a register of the capturing clock.
			const std::vector<uint32_t> *regs = seq->regs_driving(n);
			if (regs != nullptr && hops < 2)
				for (uint32_t r : *regs)
					if (e.ctx[ci].reg_domain[Elab::CLOCK][r] == flop.to && seq->regs()[r].d != Elab::none)
						todo.push_back({seq->regs()[r].d, hops + 1});
			for (auto &arc : cg.in(n))
				if (!arc.async)
					todo.push_back({arc.to, hops});
		}
		if (found == nullptr)
			continue;
		DesignFinding &f = e.dc.findings_[flop.finding];
		// The formulation rests on the data being held while the enable
		// crosses.  A register of the other clock, in this module, that
		// the data comes from and that loads a new value on every cycle
		// does not hold it.
		if (mux_data == nullptr)
			mux_data.reset(new std::map<CombNode, std::vector<CombNode>>(mux_inputs(seq)));
		std::string moving;
		{
			std::vector<CombNode> back{reg.d};
			std::set<CombNode> visited{reg.d};
			while (moving.empty() && !back.empty() && visited.size() < 4096) {
				CombNode cur = back.back();
				back.pop_back();
				if (cur == own)
					continue;
				const std::vector<uint32_t> *regs = seq->regs_driving(cur);
				if (regs != nullptr && !regs->empty()) {
					for (uint32_t r : *regs) {
						DomainId domain = e.ctx[ci].reg_domain[Elab::CLOCK][r];
						if (std::find(flop.from.begin(), flop.from.end(), domain) != flop.from.end() &&
						    !keeps_value(seq, seq->regs()[r], *mux_data)) {
							moving = Elab::bit_name(seq->graph().sigbit(seq->graph().net_bits(seq->graph().net(seq->regs()[r].q))[0]));
							break;
						}
					}
					continue;
				}
				for (auto &arc : cg.in(cur))
					if (arc.copy && !arc.async && visited.insert(arc.to).second)
						back.push_back(arc.to);
				auto mux = mux_data->find(cur);
				if (mux != mux_data->end())
					for (CombNode from : mux->second)
						if (visited.insert(from).second)
							back.push_back(from);
			}
		}
		if (!moving.empty()) {
			f.kind = "not_held";
			size_t cut = f.text.find(", with no synchronizer");
			f.text = f.text.substr(0, cut) + stringf(", with no synchronizer, when an enable synchronized from that clock allows it (%s), but the data "
								 "is not held until the enable has crossed: %s loads a new value on every cycle of its clock",
								 found->source, synchronized_wire(moving));
			continue;
		}
		if (!e.report_all) {
			f.rule.clear(); // not a finding: shown with -all
			continue;
		}
		f.kind = "qualified";
		size_t cut = f.text.find(", with no synchronizer");
		f.text = f.text.substr(0, cut) + stringf(", with no synchronizer, when an enable synchronized from that clock allows it (%s): a multi-cycle "
							 "path formulation, safe as long as the data is held until the enable has crossed",
							 found->source);
	}
}

void reconv_instance(DesignCdc::Elab &e, uint32_t ci, const ElabLaunch &synced)
{
	using Elab = DesignCdc::Elab;
	const ModuleSeq *seq = e.dc.instances_[ci].seq;
	for (uint32_t r = 0; r < seq->regs().size(); r++) {
		const ModuleSeq::Reg &reg = seq->regs()[r];
		DomainId clock = e.ctx[ci].reg_domain[Elab::CLOCK][r];
		if (reg.d == Elab::none || clock == kNoDomain)
			continue;
		// The synchronized signals this register depends on, by source domain.
		std::map<DomainId, std::vector<uint32_t>> by_source;
		for (DomainId tag : e.sets[synced.set[reg.d]])
			// A synchronized reset is not one of them: what it is combined
			// with does not matter while it is active (rules rstsync, rdc).
			if (e.tags[tag].to == clock && (!e.tags[tag].reset_flag || e.report_all))
				by_source[e.tags[tag].from].push_back(tag);
		for (auto &it : by_source) {
			if (it.second.size() < 2)
				continue;
			std::set<std::string> wires;
			std::string names;
			int shown = 0;
			for (uint32_t tag : it.second) {
				wires.insert(synchronized_wire(e.tags[tag].source));
				if (++shown <= 4)
					names += (names.empty() ? "" : ", ") + e.tags[tag].source;
			}
			if (int(it.second.size()) > 4)
				names += stringf(" and %d more", int(it.second.size()) - 4);
			std::string from = it.first == kNoDomain ? "another clock" : "clock " + e.dc.domain_name(it.first);
			if (wires.size() < 2) {
				// Every one of them is a bit of the same signal.  A Gray
				// code changes one bit at a time: whichever cycle each bit
				// arrives in, the value seen is the old one or the new one.
				bool gray = true;
				for (uint32_t tag : it.second)
					gray = gray && is_gray(e, e.tags[tag].source);
				if (gray && !e.report_all)
					continue;
				e.add_finding("cdcbus", gray ? "gray" : "recombined", ci, reg.q,
					      stringf("register combines %d bits of %s that were synchronized one by one from %s into clock %s: %s",
						      int(it.second.size()), *wires.begin(), from, e.dc.domain_name(clock),
						      gray ? "the bus holds a Gray code (`(v >> 1) ^ v`), which changes one bit at a time as long as `v` counts"
							   : "unless the bus changes one bit at a time (Gray code), it can be seen with old and new bits mixed"),
					      {"bus " + *wires.begin(), "from " + from});
				continue;
			}
			// The bits of one bus are one signal here; a Gray bus on its own
			// is fine, so it is named as such.
			names.clear();
			shown = 0;
			std::string all; // for the waivers: every one of them
			for (auto &wire : wires) {
				all += (all.empty() ? "" : ", ") + wire;
				if (++shown <= 4)
					names += (names.empty() ? "" : ", ") + wire;
			}
			if (int(wires.size()) > 4)
				names += stringf(" and %d more", int(wires.size()) - 4);
			e.add_finding("reconv", "reconvergence", ci, reg.q,
				      stringf("register combines %d signals that were synchronized separately from %s into clock %s (%s): they can "
					      "arrive in different cycles",
					      int(wires.size()), from, e.dc.domain_name(clock), names),
				      {"from " + from, "signals " + all});
		}
	}
}

} // namespace checkrtl
YOSYS_NAMESPACE_END
