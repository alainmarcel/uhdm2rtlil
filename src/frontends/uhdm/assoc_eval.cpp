/*
 * Associative arrays in an initial block (IEEE 1800-2017 7.8, 7.9)
 *
 * An associative array has no hardware meaning: it only appears in
 * testbench-style initial blocks, where every value is known at read time.
 * Such a block is evaluated here, statement by statement, with a small value
 * model -- integers, strings and associative arrays keyed by integers or
 * strings -- and each $display / $write becomes a $print cell whose
 * arguments are the CONSTANT values at that point of the block, so `sim`
 * prints what a simulator would (sv-tests chapter-7 associative-arrays-*).
 *
 * Anything the evaluator does not model makes it give up before emitting a
 * cell; the block then takes the ordinary initial-block path unchanged.
 */

#include "uhdm2rtlil.h"
#include "kernel/fmt.h"
#include <uhdm/uhdm.h>
#include <uhdm/UhdmListener.h>

#include <map>
#include <optional>

YOSYS_NAMESPACE_BEGIN

using namespace UHDM;

std::string decode_sv_string_escapes(std::string_view in);

namespace {

struct Val {
    bool is_str = false;
    std::string s;
    RTLIL::Const c;
    bool sgn = false;
};

// A key orders as an integer (two's complement at the key width, signed per
// the index type) or as a string (lexicographically), LRM 7.8.
struct Key {
    bool is_str = false;
    std::string s;
    long long i = 0;
    bool operator<(const Key& o) const { return is_str ? s < o.s : i < o.i; }
};

struct ElemType {
    bool is_str = false;
    int width = 32;
    bool sgn = true;
    bool four_state = false;
};

struct Assoc {
    ElemType key;
    ElemType elem;
    std::map<Key, Val> m;
    std::optional<Val> dflt;
};

struct GiveUp {};

ElemType type_of(UhdmImporter& imp, const typespec* ts) {
    ElemType t;
    if (!ts) throw GiveUp();
    switch (ts->UhdmType()) {
        case uhdmstring_typespec: t.is_str = true; t.width = 0; t.sgn = false; break;
        case uhdmint_typespec: t.width = 32; break;
        case uhdmbyte_typespec: t.width = 8; break;
        case uhdmshort_int_typespec: t.width = 16; break;
        case uhdmlong_int_typespec: t.width = 64; break;
        case uhdminteger_typespec: t.width = 32; t.four_state = true; break;
        case uhdmbit_typespec:
        case uhdmlogic_typespec: {
            t.width = imp.get_width_from_typespec(ts, nullptr);
            t.sgn = false;
            if (ts->UhdmType() == uhdmlogic_typespec) {
                t.four_state = true;
                t.sgn = any_cast<const logic_typespec*>(ts)->VpiSigned();
            } else {
                t.sgn = any_cast<const bit_typespec*>(ts)->VpiSigned();
            }
            if (t.width <= 0 || t.width > 64) throw GiveUp();
            break;
        }
        default: throw GiveUp();
    }
    return t;
}

const typespec* actual(const ref_typespec* r) { return r ? r->Actual_typespec() : nullptr; }

Val default_of(const ElemType& t) {
    Val v;
    v.is_str = t.is_str;
    if (!t.is_str) {
        v.c = RTLIL::Const(t.four_state ? RTLIL::State::Sx : RTLIL::State::S0, t.width);
        v.sgn = t.sgn;
    }
    return v;
}

Val fit(const Val& in, const ElemType& t) {
    if (t.is_str) {
        if (!in.is_str) throw GiveUp();
        return in;
    }
    if (in.is_str) throw GiveUp();
    Val v;
    RTLIL::SigSpec ext(in.c);
    ext.extend_u0(t.width, in.sgn);   // truncates or extends by the source's signedness
    v.c = ext.as_const();
    v.sgn = t.sgn;
    return v;
}

Val int_val(long long x, int w = 32, bool sgn = true) {
    Val v;
    v.c = RTLIL::Const((long long)x, w);
    v.sgn = sgn;
    return v;
}

long long as_ll(const Val& v) {
    if (v.is_str || !v.c.is_fully_def()) throw GiveUp();
    RTLIL::Const c = v.c;
    long long r = 0;
    for (int i = 0; i < 64; i++) {
        bool b = i < GetSize(c) ? c[i] == RTLIL::State::S1
                                : (v.sgn && GetSize(c) > 0 && c[GetSize(c) - 1] == RTLIL::State::S1);
        if (b) r |= (1LL << i);
    }
    return r;
}

Key key_of(const Val& v, const ElemType& kt) {
    Key k;
    if (kt.is_str) {
        if (!v.is_str) throw GiveUp();
        k.is_str = true;
        k.s = v.s;
    } else {
        k.i = as_ll(fit(v, kt));
        if (!kt.sgn && kt.width < 64) k.i &= ((1LL << kt.width) - 1);
    }
    return k;
}

Val val_of_key(const Key& k, const ElemType& kt) {
    if (k.is_str) { Val v; v.is_str = true; v.s = k.s; return v; }
    return int_val(k.i, kt.width, kt.sgn);
}

struct Eval {
    UhdmImporter& imp;
    const module_inst* mod = nullptr;
    int depth = 0;
    std::map<std::string, Val> vars;
    std::map<std::string, ElemType> var_types;
    std::map<std::string, Assoc> arrays;
    struct Print { std::string task; std::vector<VerilogFmtArg> args; int line; };
    std::vector<Print> prints;

    explicit Eval(UhdmImporter& i) : imp(i) {}

    Assoc& array_named(const std::string& n) {
        auto it = arrays.find(n);
        if (it == arrays.end()) throw GiveUp();
        return it->second;
    }

    Val constant_val(const constant* c) {
        std::string v(c->VpiValue());
        if (v.rfind("STRING:", 0) == 0) {
            Val r;
            r.is_str = true;
            r.s = decode_sv_string_escapes(std::string_view(v).substr(7));
            return r;
        }
        RTLIL::Const k = UhdmImporter::extract_const_from_value(v);
        if (GetSize(k) == 0) throw GiveUp();
        int sz = c->VpiSize();
        // An unsized literal is a 32-bit signed integer (LRM 5.7.1).
        bool unsized = std::string_view(c->VpiDecompile()).find('\'') == std::string_view::npos;
        int w = unsized ? 32 : (sz > 0 ? sz : GetSize(k));
        Val r;
        RTLIL::SigSpec ext(k);
        ext.extend_u0(w, false);
        r.c = ext.as_const();
        r.sgn = unsized;
        return r;
    }

    std::string base_name(const any* a) {
        if (!a) throw GiveUp();
        return std::string(a->VpiName());
    }

    // `arr.method(args)` -- from a hier_path [arr, method_func_call] or a
    // method_func_call with a prefix.
    Val method(const std::string& arr, const std::string& name, const VectorOfany* args) {
        Assoc& a = array_named(arr);
        auto arg = [&](size_t i) -> const any* {
            if (!args || i >= args->size()) return nullptr;
            return (*args)[i];
        };
        if (name == "size" || name == "num") return int_val((long long)a.m.size());
        if (name == "exists") {
            if (!arg(0)) throw GiveUp();
            return int_val(a.m.count(key_of(eval(arg(0)), a.key)) ? 1 : 0);
        }
        if (name == "delete") {
            if (arg(0)) a.m.erase(key_of(eval(arg(0)), a.key));
            else a.m.clear();
            return int_val(0);
        }
        if (name == "first" || name == "last" || name == "next" || name == "prev") {
            const any* ref = arg(0);
            if (!ref || (ref->UhdmType() != uhdmref_obj && ref->UhdmType() != uhdmref_var)) throw GiveUp();
            std::string rn(ref->VpiName());
            if (!vars.count(rn)) throw GiveUp();
            if (a.m.empty()) return int_val(0);
            std::map<Key, Val>::iterator it;
            if (name == "first") it = a.m.begin();
            else if (name == "last") it = std::prev(a.m.end());
            else {
                Key cur = key_of(vars[rn], a.key);
                if (name == "next") {
                    it = a.m.upper_bound(cur);
                    if (it == a.m.end()) return int_val(0);
                } else {
                    it = a.m.lower_bound(cur);
                    if (it == a.m.begin()) return int_val(0);
                    --it;
                }
            }
            vars[rn] = fit(val_of_key(it->first, a.key), var_types.at(rn));
            return int_val(1);
        }
        throw GiveUp();
    }

    Val read_elem(Assoc& a, const Val& idx) {
        auto it = a.m.find(key_of(idx, a.key));
        if (it != a.m.end()) return it->second;
        if (a.dflt) return *a.dflt;
        return default_of(a.elem);
    }

    Val eval(const any* e) {
        if (!e) throw GiveUp();
        switch (e->UhdmType()) {
            case uhdmconstant: return constant_val(any_cast<const constant*>(e));
            case uhdmref_obj:
            case uhdmref_var: {
                std::string n(e->VpiName());
                auto it = vars.find(n);
                if (it == vars.end()) throw GiveUp();
                return it->second;
            }
            case uhdmbit_select: {
                auto bs = any_cast<const bit_select*>(e);
                std::string n(bs->VpiName());
                if (!arrays.count(n)) throw GiveUp();
                return read_elem(arrays[n], eval(bs->VpiIndex()));
            }
            case uhdmhier_path: {
                auto hp = any_cast<const hier_path*>(e);
                if (!hp->Path_elems() || hp->Path_elems()->size() != 2) throw GiveUp();
                const any* base = (*hp->Path_elems())[0];
                const any* m = (*hp->Path_elems())[1];
                std::string arr = base_name(base);
                if (m->UhdmType() == uhdmmethod_func_call) {
                    auto mc = any_cast<const method_func_call*>(m);
                    return method(arr, std::string(mc->VpiName()), mc->Tf_call_args());
                }
                // `arr.size` / `arr.num` without parentheses
                return method(arr, std::string(m->VpiName()), nullptr);
            }
            case uhdmmethod_func_call: {
                auto mc = any_cast<const method_func_call*>(e);
                return method(base_name(mc->Prefix()), std::string(mc->VpiName()), mc->Tf_call_args());
            }
            case uhdmoperation: {
                auto op = any_cast<const operation*>(e);
                if (!op->Operands()) throw GiveUp();
                std::vector<Val> o;
                for (auto x : *op->Operands()) o.push_back(eval(x));
                auto bin = [&](auto f) {
                    if (o.size() != 2) throw GiveUp();
                    return int_val(f(as_ll(o[0]), as_ll(o[1])));
                };
                switch (op->VpiOpType()) {
                    case vpiAddOp: return bin([](long long a, long long b) { return a + b; });
                    case vpiSubOp: return bin([](long long a, long long b) { return a - b; });
                    case vpiMultOp: return bin([](long long a, long long b) { return a * b; });
                    case vpiEqOp:
                        if (o.size() == 2 && o[0].is_str && o[1].is_str) return int_val(o[0].s == o[1].s, 1, false);
                        return bin([](long long a, long long b) { return (long long)(a == b); });
                    case vpiNeqOp:
                        if (o.size() == 2 && o[0].is_str && o[1].is_str) return int_val(o[0].s != o[1].s, 1, false);
                        return bin([](long long a, long long b) { return (long long)(a != b); });
                    default: throw GiveUp();
                }
            }
            default: throw GiveUp();
        }
    }

    void assign(const assignment* a) {
        const any* lhs = a->Lhs();
        if (!lhs || !a->Rhs()) throw GiveUp();
        if (a->VpiOpType() != 0 && a->VpiOpType() != vpiAssignmentOp) throw GiveUp();
        if (lhs->UhdmType() == uhdmref_obj || lhs->UhdmType() == uhdmref_var) {
            std::string n(lhs->VpiName());
            if (arrays.count(n)) {
                // whole-array copy: `w = words`
                const any* r = a->Rhs();
                if (r->UhdmType() != uhdmref_obj && r->UhdmType() != uhdmref_var) throw GiveUp();
                std::string rn(r->VpiName());
                if (!arrays.count(rn)) throw GiveUp();
                Assoc copy = arrays[rn];
                Assoc& dst = arrays[n];
                if (copy.key.is_str != dst.key.is_str || copy.elem.is_str != dst.elem.is_str) throw GiveUp();
                dst.m = copy.m;
                return;
            }
            if (!vars.count(n)) throw GiveUp();
            vars[n] = fit(eval(a->Rhs()), var_types[n]);
            return;
        }
        if (lhs->UhdmType() == uhdmbit_select) {
            auto bs = any_cast<const bit_select*>(lhs);
            std::string n(bs->VpiName());
            if (!arrays.count(n)) throw GiveUp();
            Assoc& arr = arrays[n];
            Key k = key_of(eval(bs->VpiIndex()), arr.key);
            arr.m[k] = fit(eval(a->Rhs()), arr.elem);
            return;
        }
        throw GiveUp();
    }

    void display(const sys_func_call* call) {
        Print p;
        p.task = std::string(call->VpiName());
        p.line = call->VpiLineNo();
        if (auto args = call->Tf_call_args()) {
            bool first = true;
            for (auto arg : *args) {
                VerilogFmtArg vfa = {};
                vfa.src = LogSourceLocation("", p.line);
                Val v = eval(arg);
                if (v.is_str) {
                    vfa.type = VerilogFmtArg::STRING;
                    vfa.str = v.s;
                    vfa.sig = RTLIL::Const(v.s);
                } else {
                    if (first) throw GiveUp();   // a non-literal format
                    vfa.type = VerilogFmtArg::INTEGER;
                    vfa.sig = v.c;
                    vfa.signed_ = v.sgn;
                }
                first = false;
                p.args.push_back(vfa);
            }
        }
        prints.push_back(std::move(p));
    }

    // `fun(arraya)`: a task of this module whose formals are all INPUTS.
    // Arguments pass by value (an associative array is copied, LRM 7.9.10);
    // the formals shadow module names for the duration of the body.
    void call_task(const task_call* tc) {
        if (!mod || !mod->Task_funcs() || ++depth > 16) throw GiveUp();
        const task* tk = nullptr;
        for (auto tf : *mod->Task_funcs())
            if (tf->UhdmType() == uhdmtask && tf->VpiName() == tc->VpiName())
                tk = any_cast<const task*>(tf);
        if (!tk || !tk->Stmt()) throw GiveUp();
        if (tk->Variables() && !tk->Variables()->empty()) throw GiveUp();
        const VectorOfio_decl* ios = tk->Io_decls();
        const VectorOfany* args = tc->Tf_call_args();
        size_t nio = ios ? ios->size() : 0, nargs = args ? args->size() : 0;
        if (nio != nargs) throw GiveUp();
        std::map<std::string, std::optional<Val>> saved_vars;
        std::map<std::string, std::optional<Assoc>> saved_arrays;
        std::map<std::string, std::optional<ElemType>> saved_types;
        std::vector<std::pair<std::string, Val>> new_vars;
        std::vector<std::pair<std::string, Assoc>> new_arrays;
        for (size_t i = 0; i < nio; i++) {
            const io_decl* io = (*ios)[i];
            if (io->VpiDirection() != vpiInput) throw GiveUp();
            std::string n(io->VpiName());
            const typespec* ts = actual(io->Typespec());
            const any* arg = (*args)[i];
            // `string arrayb[int]`: the element typespec plus a range whose
            // bound reads "associative".
            bool assoc_formal = false;
            if (io->Ranges())
                for (auto r : *io->Ranges())
                    if (auto rx = dynamic_cast<const constant*>(r->Right_expr()))
                        if (rx->VpiValue() == "STRING:associative") assoc_formal = true;
            if (auto ats = dynamic_cast<const array_typespec*>(ts))
                if (ats->VpiArrayType() == vpiAssocArray) assoc_formal = true;
            if (assoc_formal) {
                if (arg->UhdmType() != uhdmref_obj && arg->UhdmType() != uhdmref_var) throw GiveUp();
                std::string an(arg->VpiName());
                if (!arrays.count(an)) throw GiveUp();
                if (ts && !dynamic_cast<const array_typespec*>(ts) &&
                    type_of(imp, ts).is_str != arrays[an].elem.is_str)
                    throw GiveUp();
                new_arrays.push_back({n, arrays[an]});
            } else {
                ElemType t = type_of(imp, ts);
                new_vars.push_back({n, fit(eval(arg), t)});
                saved_types[n] = var_types.count(n) ? std::optional<ElemType>(var_types[n]) : std::nullopt;
                var_types[n] = t;
            }
        }
        for (auto& [n, v] : new_vars) {
            saved_vars[n] = vars.count(n) ? std::optional<Val>(vars[n]) : std::nullopt;
            vars[n] = v;
        }
        for (auto& [n, a] : new_arrays) {
            saved_arrays[n] = arrays.count(n) ? std::optional<Assoc>(arrays[n]) : std::nullopt;
            arrays[n] = a;
        }
        stmt(tk->Stmt());
        for (auto& [n, v] : saved_vars) { if (v) vars[n] = *v; else vars.erase(n); }
        for (auto& [n, a] : saved_arrays) { if (a) arrays[n] = *a; else arrays.erase(n); }
        for (auto& [n, t] : saved_types) { if (t) var_types[n] = *t; else var_types.erase(n); }
        --depth;
    }

    void stmt(const any* s) {
        if (!s) return;
        switch (s->UhdmType()) {
            case uhdmbegin:
            case uhdmnamed_begin: {
                VectorOfany* stmts = s->UhdmType() == uhdmbegin
                    ? any_cast<const UHDM::begin*>(s)->Stmts()
                    : any_cast<const named_begin*>(s)->Stmts();
                if (auto sc = dynamic_cast<const scope*>(s))
                    if (sc->Variables() && !sc->Variables()->empty()) throw GiveUp();
                if (stmts) for (auto x : *stmts) stmt(x);
                return;
            }
            case uhdmassignment: assign(any_cast<const assignment*>(s)); return;
            case uhdmtask_call: call_task(any_cast<const task_call*>(s)); return;
            case uhdmmethod_func_call: (void)eval(s); return;
            case uhdmsys_func_call: {
                auto call = any_cast<const sys_func_call*>(s);
                std::string n(call->VpiName());
                if (n == "$display" || n == "$write") { display(call); return; }
                throw GiveUp();
            }
            default: throw GiveUp();
        }
    }
};

bool refs_assoc(const any* s) {
    struct Finder : public UhdmListener {
        bool found = false;
        void enterArray_var(const array_var* const o) override {
            if (o->VpiArrayType() == vpiAssocArray) found = true;
        }
    };
    Finder f;
    f.listenAny(s);
    return f.found;
}

}  // namespace

bool UhdmImporter::import_initial_assoc_eval(const process_stmt* uhdm_process) {
    const any* body = uhdm_process->Stmt();
    if (!body || !current_instance) return false;
    const module_inst* mod = current_instance;
    if (!mod->Variables()) return false;
    // Only blocks that touch an associative array of this module.
    bool module_has_assoc = false;
    for (auto v : *mod->Variables())
        if (v->UhdmType() == uhdmarray_var &&
            any_cast<const array_var*>(v)->VpiArrayType() == vpiAssocArray)
            module_has_assoc = true;
    if (!module_has_assoc) return false;

    Eval ev(*this);
    ev.mod = mod;
    try {
        for (auto v : *mod->Variables()) {
            std::string n(v->VpiName());
            if (v->UhdmType() == uhdmarray_var) {
                auto av = any_cast<const array_var*>(v);
                if (av->VpiArrayType() != vpiAssocArray) continue;
                Assoc a;
                auto ats = dynamic_cast<const array_typespec*>(actual(av->Typespec()));
                if (!ats || !ats->Index_typespec()) throw GiveUp();
                a.key = type_of(*this, actual(ats->Index_typespec()));
                const typespec* ets = actual(ats->Elem_typespec());
                if (!ets && av->Variables() && !av->Variables()->empty())
                    if (auto ev0 = dynamic_cast<const expr*>(av->Variables()->at(0)))
                        ets = actual(ev0->Typespec());
                a.elem = type_of(*this, ets);
                if (const expr* init = av->Expr()) {
                    // `= '{default: v}`
                    auto op = dynamic_cast<const operation*>(init);
                    if (!op || !op->Operands()) throw GiveUp();
                    for (auto o : *op->Operands()) {
                        auto tp = dynamic_cast<const tagged_pattern*>(o);
                        if (!tp || !actual(tp->Typespec()) ||
                            actual(tp->Typespec())->VpiName() != "default")
                            throw GiveUp();
                        a.dflt = fit(ev.eval(tp->Pattern()), a.elem);
                    }
                }
                ev.arrays[n] = a;
                continue;
            }
            auto ex = dynamic_cast<const expr*>(v);
            if (!ex) continue;
            ElemType t;
            try { t = type_of(*this, actual(ex->Typespec())); } catch (GiveUp&) { continue; }
            ev.var_types[n] = t;
            ev.vars[n] = default_of(t);
            if (auto var = dynamic_cast<const variables*>(v))
                if (var->Expr()) ev.vars[n] = fit(ev.eval(var->Expr()), t);
        }
        if (!refs_assoc(body)) return false;
        ev.stmt(body);
    } catch (GiveUp&) {
        if (mode_debug)
            uhdm_trace("    initial block with an associative array: not evaluated (unsupported construct)\n");
        return false;
    }

    std::string mod_name = module->name.str();
    for (auto& p : ev.prints) {
        RTLIL::Cell* cell = module->addCell(NEW_ID, ID($print));
        cell->setParam(ID::TRG_WIDTH, 0);
        cell->setParam(ID::TRG_ENABLE, false);
        cell->setParam(ID::TRG_POLARITY, RTLIL::Const());
        cell->setParam(ID::PRIORITY, --last_effect_priority);
        cell->setPort(ID::TRG, RTLIL::SigSpec());
        cell->setPort(ID::EN, RTLIL::State::S1);
        add_src_attribute(cell->attributes, uhdm_process);
        Fmt fmt;
        std::string task = p.task;
        fmt.parse_verilog(p.args, /*sformat_like=*/false, 10, task, mod_name);
        if (task == "$display") fmt.append_literal("\n");
        fmt.emit_rtlil(cell);
    }
    uhdm_trace("    initial block with an associative array evaluated: %d $print cell(s)\n",
               (int)ev.prints.size());
    return true;
}

YOSYS_NAMESPACE_END
