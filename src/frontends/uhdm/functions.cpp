// Function support for UHDM to RTLIL conversion
// This file contains all function-related code including:
// - Function call evaluation (compile-time and runtime)
// - Recursive function support
// - Function output parameters
// - Function inlining and process generation

#include "uhdm2rtlil.h"
#include <uhdm/uhdm.h>
#include <uhdm/function.h>
#include <uhdm/func_call.h>
#include <uhdm/assignment.h>
#include <uhdm/operation.h>
#include <uhdm/constant.h>
#include <uhdm/ref_obj.h>
#include <uhdm/bit_select.h>
#include <uhdm/param_assign.h>
#include <uhdm/continue_stmt.h>
#include <uhdm/break_stmt.h>
#include <uhdm/module_inst.h>
#include <uhdm/var_select.h>
#include <uhdm/array_var.h>
#include <uhdm/array_typespec.h>
#include <uhdm/if_else.h>
#include <uhdm/if_stmt.h>
#include <uhdm/begin.h>
#include <uhdm/named_begin.h>
#include <uhdm/UhdmListener.h>
#include <uhdm/io_decl.h>
#include <uhdm/logic_var.h>
#include <uhdm/integer_var.h>
#include <uhdm/ref_typespec.h>
#include <uhdm/logic_typespec.h>
#include <uhdm/variables.h>
#include <uhdm/integer_typespec.h>
#include <uhdm/int_typespec.h>
#include <uhdm/short_int_typespec.h>
#include <uhdm/long_int_typespec.h>
#include <uhdm/byte_typespec.h>
#include <uhdm/bit_typespec.h>
#include <uhdm/case_stmt.h>
#include <uhdm/case_item.h>
#include <uhdm/for_stmt.h>
#include <uhdm/while_stmt.h>
#include <uhdm/repeat.h>
#include <uhdm/return_stmt.h>
#include <functional>
#include <uhdm/enum_const.h>
#include <uhdm/range.h>
#include <uhdm/parameter.h>

YOSYS_NAMESPACE_BEGIN

// Evaluate function call at compile time (for initial blocks)
RTLIL::Const UhdmImporter::evaluate_function_call(const UHDM::function* func_def,
                                                  const std::vector<RTLIL::Const>& const_args,
                                                  std::map<std::string, RTLIL::Const>& output_params) {
    if (!func_def) {
        log_error("Function definition is null in evaluate_function_call\n");
        return RTLIL::Const();
    }
    // Clear any stale loop-control flags from a prior evaluation.
    func_loop_break_ = false;
    func_loop_continue_ = false;

    // Recursion depth limit to prevent infinite loops
    static int recursion_depth = 0;
    // A step budget over one OUTERMOST evaluation: each loop is capped and
    // so is the recursion depth, but not their product.  GHDL issue615's
    // sincos() runs math_real's cos/sin bodies per element and the whole
    // evaluation is repeated per reference -- read_uhdm grew past 50 GB.
    // Past the budget the call is not a constant (X), like a too-deep
    // recursion.
    static bool outer_running = false;
    if (recursion_depth == 0 && !outer_running) {
        outer_running = true;
        feval_steps_ = 0;
        feval_over_budget_ = false;
        RTLIL::Const r;
        try {
            r = evaluate_function_call(func_def, const_args, output_params);
        } catch (...) { outer_running = false; throw; }
        outer_running = false;
        if (feval_over_budget_) {
            warn_once(stringf("compile-time evaluation of function '%s' exceeds %lld "
                              "statements; its value is not a constant",
                              std::string(func_def->VpiName()).c_str(),
                              (long long)kFevalStepBudget));
            r = RTLIL::Const(RTLIL::State::Sx, r.size() > 0 ? r.size() : 32);
        }
        return r;
    }
    if (recursion_depth > 1000) {
        log_warning("Recursion depth limit exceeded in evaluate_function_call for '%s'\n",
                    std::string(func_def->VpiName()).c_str());
        return RTLIL::Const(0, 32);
    }
    recursion_depth++;

    std::string func_name = std::string(func_def->VpiName());
    log("Evaluating function %s at compile time\n", func_name.c_str());


    // Reset per-call state for function-local unpacked arrays.  The flat-
    // storage layout in `local_vars` is tracked in this map; keep it scoped
    // to a single call.
    auto saved_array_widths = array_local_element_widths;
    array_local_element_widths.clear();
    auto saved_array_dims = array_local_unpacked_dims;
    array_local_unpacked_dims.clear();
    auto saved_array_names = array_local_unpacked_names;
    array_local_unpacked_names.clear();
    auto saved_array_1d = array_local_1d_bounds;
    array_local_1d_bounds.clear();
    auto saved_decl_widths = local_declared_widths;
    local_declared_widths.clear();

    // Create local variable map and initialize with parameters
    std::map<std::string, RTLIL::Const> local_vars;
    
    // Helper: extract signedness from an io_decl/variable typespec
    auto typespec_is_signed = [](const UHDM::typespec* ts) -> bool {
        if (!ts) return false;
        switch (ts->UhdmType()) {
            case uhdmlogic_typespec:
                if (auto t = dynamic_cast<const UHDM::logic_typespec*>(ts)) return t->VpiSigned();
                break;
            case uhdmint_typespec:
                if (auto t = dynamic_cast<const UHDM::int_typespec*>(ts)) return t->VpiSigned();
                break;
            case uhdminteger_typespec:
                if (auto t = dynamic_cast<const UHDM::integer_typespec*>(ts)) return t->VpiSigned();
                break;
            case uhdmshort_int_typespec:
                if (auto t = dynamic_cast<const UHDM::short_int_typespec*>(ts)) return t->VpiSigned();
                break;
            case uhdmlong_int_typespec:
                if (auto t = dynamic_cast<const UHDM::long_int_typespec*>(ts)) return t->VpiSigned();
                break;
            case uhdmbyte_typespec:
                if (auto t = dynamic_cast<const UHDM::byte_typespec*>(ts)) return t->VpiSigned();
                break;
            case uhdmbit_typespec:
                if (auto t = dynamic_cast<const UHDM::bit_typespec*>(ts)) return t->VpiSigned();
                break;
            default:
                break;
        }
        return false;
    };

    // Map input parameters to their values, resizing each argument to the
    // formal parameter's declared width with sign- or zero-extension.
    // Without this, a narrow argument (e.g. an 8-bit slice passed to a
    // 24-bit input) would leave bitwise operations on `inp` operating at
    // the wrong width — e.g. `~inp` would produce only 8 bits.
    int arg_idx = 0;
    if (func_def->Io_decls()) {
        for (auto io : *func_def->Io_decls()) {
            if (io->VpiDirection() == vpiInput && arg_idx < (int)const_args.size()) {
                std::string param_name = std::string(io->VpiName());
                int formal_width = get_width(io, current_instance);
                if (formal_width <= 0) formal_width = const_args[arg_idx].size();
                bool formal_signed = false;
                if (io->Typespec() && io->Typespec()->Actual_typespec())
                    formal_signed = typespec_is_signed(io->Typespec()->Actual_typespec());

                RTLIL::Const arg = const_args[arg_idx++];
                if (arg.size() != formal_width) {
                    RTLIL::SigSpec sig(arg);
                    if (sig.size() < formal_width)
                        sig.extend_u0(formal_width, formal_signed);
                    else
                        sig = sig.extract(0, formal_width);
                    arg = sig.as_const();
                }
                // Tag the argument's signedness via CONST_FLAG_SIGNED so it
                // propagates through copy assignments (e.g. `f = inp`) in the
                // body — needed for SV-style assignment widening at the end.
                if (formal_signed) arg.flags |= RTLIL::CONST_FLAG_SIGNED;
                local_vars[param_name] = arg;
                // A packed multi-dim FORMAL (`bit [N-1:0][15:0] sub_n_list`)
                // needs its inner element width registered exactly like a
                // local, or `sub[i-1]` inside the body reads ONE bit.
                // rggen_or_reducer's get_offset_list takes SUB_N_LIST that
                // way and folded OFFSET_LIST to all zeros, so the reducer
                // read entries 0..2 for every slot and lost entries 3 and 4
                // (block_0 / block_1 / uart_csr readback muxes, N >= 5).
                if (io->Typespec() && io->Typespec()->Actual_typespec()) {
                    const UHDM::typespec* fts = io->Typespec()->Actual_typespec();
                    const UHDM::VectorOfrange* rgs = nullptr;
                    const UHDM::ref_typespec* elem = nullptr;
                    if (fts->UhdmType() == uhdmlogic_typespec) {
                        auto lt = any_cast<const UHDM::logic_typespec*>(fts);
                        rgs = lt->Ranges(); elem = lt->Elem_typespec();
                    } else if (fts->UhdmType() == uhdmbit_typespec) {
                        rgs = any_cast<const UHDM::bit_typespec*>(fts)->Ranges();
                    }
                    int inner_w = 0;
                    if (rgs && rgs->size() >= 2) {
                        auto ri = rgs->at(rgs->size() - 1);
                        if (ri->Left_expr() && ri->Right_expr()) {
                            int l = evaluate_single_operand(ri->Left_expr(), local_vars).as_int();
                            int r = evaluate_single_operand(ri->Right_expr(), local_vars).as_int();
                            inner_w = std::abs(l - r) + 1;
                        }
                    } else if (elem && elem->Actual_typespec()) {
                        inner_w = get_width_from_typespec(elem->Actual_typespec(), current_instance);
                    }
                    if (inner_w > 1 && inner_w < formal_width)
                        array_local_element_widths[param_name] = inner_w;
                }
                log("  Setting input parameter %s = %s (formal_width=%d, signed=%d)\n",
                    param_name.c_str(), arg.as_string().c_str(),
                    formal_width, (int)formal_signed);
            } else if (io->VpiDirection() == vpiOutput) {
                // Initialize output parameters with the formal width
                std::string param_name = std::string(io->VpiName());
                int width = get_width(io, current_instance);
                if (width <= 0) width = 32;
                local_vars[param_name] = RTLIL::Const(0, width);
            }
        }
    }

    // Initialize function return value with actual width from return type
    int ret_width = 32; // Default 32-bit
    bool ret_signed = false;
    if (func_def->Return()) {
        ret_width = get_width(func_def->Return(), current_instance);
        // A VHDL unconstrained return (a vector sized by its argument, a
        // string sized by its literals) measures one bit by its type.
        std::vector<RTLIL::SigSpec> sargs(const_args.begin(), const_args.end());
        if (int uw = vhdl_unconstrained_return_width(func_def, sargs); uw > 0)
            ret_width = uw;
        if (ret_width <= 0) ret_width = 32;
        if (func_def->Return()->Typespec() && func_def->Return()->Typespec()->Actual_typespec())
            ret_signed = typespec_is_signed(func_def->Return()->Typespec()->Actual_typespec());
    }
    local_vars[func_name] = RTLIL::Const(0, ret_width);

    // Seed function-local variables that carry a declaration initializer
    // (`logic [4:0][1:0] c = 10'h100`) so the body reads the right value
    // (SelectGivenBySelectOnParameterInFunction).
    if (func_def->Variables()) {
        for (auto var : *func_def->Variables()) {
            std::string var_name = std::string(var->VpiName());
            if (var_name == func_name || local_vars.count(var_name)) continue;
            // Function-scope locals (a non-ANSI function's `reg [63:0]
            // tbl [0:3];` after its `input` items) are declared like
            // block-scope ones: storage width and element geometry.
            int width = declare_function_local(var, local_vars);
            local_vars[var_name] = RTLIL::Const(0, width);
            if (width > 0) local_declared_widths[var_name] = width;
            uhdm_trace("    Declared local variable %s in function scope (width=%d)\n",
                var_name.c_str(), width);
            if (auto v = dynamic_cast<const UHDM::variables*>(var)) {
                if (v->Expr()) {
                    RTLIL::Const init = evaluate_single_operand(v->Expr(), local_vars);
                    if (!init.empty())
                        local_vars[var_name] = init;
                }
            }
        }
    }

    // Evaluate the function body
    if (func_def->Stmt()) {
        RTLIL::Const result = evaluate_function_stmt(func_def->Stmt(), local_vars, func_name);
        // The function might have modified its return value
        if (local_vars.count(func_name)) {
            result = local_vars[func_name];
        }
    }
    
    // Extract output parameters
    if (func_def->Io_decls()) {
        for (auto io : *func_def->Io_decls()) {
            if (io->VpiDirection() == vpiOutput) {
                std::string param_name = std::string(io->VpiName());
                if (local_vars.count(param_name)) {
                    output_params[param_name] = local_vars[param_name];
                    log("  Output parameter %s = %s\n", param_name.c_str(),
                        local_vars[param_name].as_string().c_str());
                }
            }
        }
    }
    
    // Return the function's result, clamped to the declared return width.
    // The body may assign a wider constant (e.g. 64-bit input -1 to a 32-bit
    // return variable), so we truncate to ret_width.  When the body assigns
    // a narrower value, sign-extend if EITHER the return type is signed OR
    // the body's last assignment came from a signed source (tracked via
    // CONST_FLAG_SIGNED propagated from input parameters).  This matches
    // SV's assignment-widening rule: a signed RHS sign-extends to fit a
    // wider LHS even when the LHS itself is unsigned.
    recursion_depth--;
    array_local_element_widths = saved_array_widths;
    array_local_unpacked_dims = saved_array_dims;
    array_local_unpacked_names = saved_array_names;
    array_local_1d_bounds = saved_array_1d;
    local_declared_widths = saved_decl_widths;
    if (local_vars.count(func_name)) {
        RTLIL::Const result = local_vars[func_name];
        if ((int)result.size() != ret_width) {
            bool effective_signed = ret_signed
                || (result.flags & RTLIL::CONST_FLAG_SIGNED);
            RTLIL::SigSpec sig(result);
            if (sig.size() < ret_width)
                sig.extend_u0(ret_width, effective_signed);
            else
                sig = sig.extract(0, ret_width);
            result = sig.as_const();
            if (ret_signed) result.flags |= RTLIL::CONST_FLAG_SIGNED;
        }
        log("  Function result = %s\n", result.as_string().c_str());
        return result;
    }

    array_local_element_widths = saved_array_widths;
    array_local_unpacked_dims = saved_array_dims;
    array_local_unpacked_names = saved_array_names;
    array_local_1d_bounds = saved_array_1d;
    local_declared_widths = saved_decl_widths;
    return RTLIL::Const(0, 32);
}

bool UhdmImporter::flat_unpacked_index(const std::vector<std::pair<int,int>>& dims,
                                       const std::vector<int>& indices, int& flat) {
    if (dims.empty() || indices.size() != dims.size()) return false;
    flat = 0;
    for (size_t k = 0; k < dims.size(); k++) {
        int off = indices[k] - dims[k].second;
        if (off < 0 || off >= dims[k].first) return false;
        flat = flat * dims[k].first + off;
    }
    return true;
}

// Helper to evaluate statements during compile-time function evaluation
// Compile-time case item match honouring casez (`z`/`?` bits) and casex
// (`x`/`z` bits) wildcards in the ITEM; an exact `case` compares all bits.
static bool case_const_matches(const case_stmt* cs, const RTLIL::Const& sel, const RTLIL::Const& item) {
    int ct = cs ? cs->VpiCaseType() : vpiCaseExact;
    int w = std::max(sel.size(), item.size());
    for (int i = 0; i < w; i++) {
        RTLIL::State ib = i < item.size() ? item[i] : RTLIL::State::S0;
        RTLIL::State sb = i < sel.size() ? sel[i] : RTLIL::State::S0;
        if (ib == RTLIL::State::Sa) continue;
        if (ct == vpiCaseZ && ib == RTLIL::State::Sz) continue;
        if (ct == vpiCaseX && (ib == RTLIL::State::Sz || ib == RTLIL::State::Sx)) continue;
        if (ib != sb) return false;
    }
    return true;
}

// Declare one function-local variable for the compile-time evaluator and
// return its storage width.  Shared by block-scope declarations (`begin`
// Variables()) and FUNCTION-scope ones (`function::Variables()`, where a
// non-ANSI function's tf_item declarations land); until the latter went
// through here, `reg [63:0] tbl [0:3];` after an `input` declaration was
// never declared at all -- every `tbl[i]` was a one-bit write and an empty
// read.
int UhdmImporter::declare_function_local(const UHDM::any* var,
                                         std::map<std::string, RTLIL::Const>& scope_vars) {
    std::string var_name = std::string(var->VpiName());
    // For an unpacked array_var (e.g. `reg [3:0] state[4]`),
    // flatten the storage into a single wide Const where
    // element `i` occupies bits `[i*ew + ew - 1 : i*ew]`.
    // Bit-select / var-select access on the array is handled
    // below using the same offset arithmetic.
    int width = 0;
    if (var->UhdmType() == uhdmarray_var) {
        auto av = any_cast<const array_var*>(var);
        int elem_w = 1;
        if (av->Variables() && !av->Variables()->empty())
            elem_w = get_width(av->Variables()->at(0), current_instance);
        // Surelog stores the array's unpacked dimensions inside
        // its typespec (`array_typespec::Ranges()`), not on the
        // array_var directly.  Walk to the typespec.
        VectorOfrange* ranges = nullptr;
        if (av->Typespec()) {
            if (auto rt = av->Typespec()->Actual_typespec()) {
                if (rt->UhdmType() == uhdmarray_typespec) {
                    auto ats = any_cast<const array_typespec*>(rt);
                    ranges = ats->Ranges();
                    // A TYPEDEF'd unpacked array local
                    // (`typedef int unsigned perm_t [W];
                    // perm_t p;`) has no inner Variables():
                    // its element type is the typespec's
                    // Elem_typespec.  Left at 1 bit, the
                    // function's whole result packed one
                    // bit per element (common_cells
                    // cc_sub_per_hash get_permutations).
                    if ((!av->Variables() || av->Variables()->empty()) &&
                        ats->Elem_typespec() &&
                        ats->Elem_typespec()->Actual_typespec()) {
                        int ew = get_width_from_typespec(
                            ats->Elem_typespec()->Actual_typespec(),
                            current_instance);
                        if (ew > 1) elem_w = ew;
                    }
                }
            }
        }
        int total = 1;
        std::vector<std::pair<int,int>> udims;
        if (ranges) {
            for (auto r : *ranges) {
                if (r->Left_expr() && r->Right_expr()) {
                    RTLIL::Const lv = evaluate_single_operand(r->Left_expr(), scope_vars);
                    RTLIL::Const rv = evaluate_single_operand(r->Right_expr(), scope_vars);
                    int left = lv.size() > 0 ? lv.as_int() : 0;
                    int right = rv.size() > 0 ? rv.as_int() : 0;
                    total *= std::abs(left - right) + 1;
                    udims.push_back({std::abs(left - right) + 1,
                                     std::min(left, right)});
                }
            }
        }
        width = total * elem_w;
        array_local_element_widths[var_name] = elem_w;
        // A MULTI-dim unpacked local (`int unsigned p [R][W]`,
        // common_cells cc_sub_per_hash's permutation tables):
        // `p[r][i]` is element (r*W + i), not bit i of
        // element r — record the dims for the select sites.
        if (udims.size() >= 2)
            array_local_unpacked_dims[var_name] = udims;
        else if (udims.size() == 1)
            array_local_1d_bounds[var_name] = {udims[0].second, udims[0].first};
        else
            array_local_1d_bounds.erase(var_name);
        uhdm_trace("    array_var %s: elem_w=%d, total=%d, width=%d\n",
            var_name.c_str(), elem_w, total, width);
    } else if (var->UhdmType() == uhdmpacked_array_var) {
        // Packed array of (e.g.) enums: `sp2v_e [1:0] out` — element
        // width comes from Elements()[0], total from get_width.  Register
        // the element width so `out[0] = X` writes a whole element slice
        // rather than a single bit.
        auto pav = any_cast<const packed_array_var*>(var);
        width = get_width(var, current_instance);
        int elem_w = 1;
        if (pav->Elements() && !pav->Elements()->empty())
            if (auto e0 = dynamic_cast<const UHDM::any*>((*pav->Elements())[0]))
                elem_w = get_width(e0, current_instance);
        if (elem_w > 0) array_local_element_widths[var_name] = elem_w;
        uhdm_trace("    packed_array_var %s: elem_w=%d, width=%d\n",
            var_name.c_str(), elem_w, width);
    } else {
        width = get_width(var, current_instance);
        // A packed multi-dimensional local (`logic [4:0][1:0]
        // result`, often via a typedef) needs its inner element
        // width registered so element / part-select access
        // (`result[i]`, `result[i][hi:lo]`) slices the right
        // bits in const-eval (BitSelectPartSelectInFunction).
        // `bit [N-1:0][15:0] list` is a bit_typespec, NOT a logic_typespec,
        // and this branch only looked at the latter -- so no element width
        // was registered, `list[i] = chunk` wrote ONE bit, and the local
        // became a bitmask of "chunk was nonzero".  rggen_or_reducer's
        // get_sub_n_list builds its reduction schedule exactly that way;
        // every `SUB_N_LIST[i] == 2` then compared 1 == 2, the reducer took
        // its ELSE arm with no OR at all, and rggen_mux dropped every entry
        // but the first (19 of 64 input vectors wrong; block_0 / block_1 /
        // uart_csr diverged with it).  It hid behind the default N = 1, where
        // the else arm IS the right one.  A bit_typespec carries Ranges() and
        // no Elem_typespec.
        if (auto v = dynamic_cast<const UHDM::variables*>(var)) {
            const UHDM::typespec* ats = (v->Typespec() ? v->Typespec()->Actual_typespec() : nullptr);
            const UHDM::VectorOfrange* rgs = nullptr;
            const UHDM::ref_typespec* elem = nullptr;
            if (ats && ats->UhdmType() == uhdmlogic_typespec) {
                auto lt = any_cast<const UHDM::logic_typespec*>(ats);
                rgs = lt->Ranges();
                elem = lt->Elem_typespec();
            } else if (ats && ats->UhdmType() == uhdmbit_typespec) {
                rgs = any_cast<const UHDM::bit_typespec*>(ats)->Ranges();
            }
            if (ats && (rgs || elem)) {
                int inner_w = 0;
                if (rgs && rgs->size() >= 2) {
                    auto ri = rgs->at(rgs->size() - 1);
                    if (ri->Left_expr() && ri->Right_expr()) {
                        int l = evaluate_single_operand(ri->Left_expr(), scope_vars).as_int();
                        int r = evaluate_single_operand(ri->Right_expr(), scope_vars).as_int();
                        inner_w = std::abs(l - r) + 1;
                    }
                } else if (elem && elem->Actual_typespec()) {
                    inner_w = get_width_from_typespec(elem->Actual_typespec(), current_instance);
                }
                if (inner_w > 1 && inner_w < width)
                    array_local_element_widths[var_name] = inner_w;
            } else {
            }
        } else {
        }
    }
    if (var->UhdmType() == uhdmarray_var)
        array_local_unpacked_names.insert(var_name);
    return width;
}

RTLIL::Const UhdmImporter::evaluate_function_stmt(const UHDM::any* stmt,
                                                  std::map<std::string, RTLIL::Const>& local_vars,
                                                  const std::string& func_name) {
    if (!stmt) return RTLIL::Const();
    if (feval_over_budget_ || ++feval_steps_ > kFevalStepBudget) {
        feval_over_budget_ = true;
        func_loop_break_ = true;     // unwind every enclosing loop
        return RTLIL::Const();
    }

    int stmt_type = stmt->VpiType();

    // A bare `i++` / `i--` statement (typically a for-loop's inc): Surelog
    // emits an operation node, not an assignment.  Without this the inc
    // silently no-oped and the compile-time for-loop above never advanced —
    // fpnew_pkg's min/max_fp_width spun to the iteration limit and every
    // dependent width folded to 0.
    if (stmt_type == vpiOperation) {
        auto op = any_cast<const operation*>(stmt);
        int ot = op ? op->VpiOpType() : 0;
        if ((ot == vpiPostIncOp || ot == vpiPreIncOp ||
             ot == vpiPostDecOp || ot == vpiPreDecOp) &&
            op->Operands() && op->Operands()->size() == 1) {
            std::string vn = std::string((*op->Operands())[0]->VpiName());
            auto it = local_vars.find(vn);
            if (it != local_vars.end()) {
                int delta = (ot == vpiPostIncOp || ot == vpiPreIncOp) ? 1 : -1;
                RTLIL::Const nv(it->second.as_int() + delta, it->second.size());
                it->second = nv;
                return nv;
            }
        }
    }

    switch (stmt_type) {
        case vpiParamAssign: {
            // Block-scoped `localparam` (e.g. `localparam other_mult = 2;`
            // inside `begin : op_j`).  Surelog emits these as
            // statements with the param's LHS + RHS, so evaluate the
            // RHS at compile time and stash it in `local_vars` so any
            // subsequent reference resolves to the constant value.
            const param_assign* pa = any_cast<const param_assign*>(stmt);
            if (pa && pa->Lhs() && pa->Rhs()) {
                std::string pname = std::string(pa->Lhs()->VpiName());
                if (!pname.empty()) {
                    RTLIL::Const pval =
                        evaluate_single_operand(pa->Rhs(), local_vars);
                    local_vars[pname] = pval;
                    uhdm_trace("    Declared local param %s = %s\n",
                        pname.c_str(),
                        pval.size() <= 32 ? std::to_string(pval.as_int()).c_str() : "<wide>");
                }
            }
            return RTLIL::Const();
        }
        case vpiAssignment: {
            const assignment* assign = any_cast<const assignment*>(stmt);

            // Get LHS info
            std::string lhs_name;
            bool is_bit_select = false;
            int bit_index = 0;
            // Array-aware LHS info: when the bit_select / var_select target is
            // an unpacked array_var (e.g. function-local `reg [3:0] state[4]`),
            // we splice element_width bits at element_offset rather than
            // single-bit assignment.
            bool lhs_is_array_element = false;
            int lhs_array_offset = 0;
            int lhs_array_element_width = 0;
            bool lhs_is_array_bit = false;
            int lhs_array_bit_offset = 0;
            // `result[i][hi:lo] = ...` on a packed multi-dim local: splice a
            // RANGE of bits starting at lhs_range_offset.
            bool lhs_is_range = false;
            int lhs_range_offset = 0;
            int lhs_range_width = 0;

            if (assign->Lhs()) {
                int lhs_type = assign->Lhs()->VpiType();
                if (lhs_type == vpiRefObj ||
                    lhs_type == vpiRefVar) {
                    // Both `ref_obj` (e.g. inc-stmt `i = i + 1`) and `ref_var`
                    // (e.g. init-stmt `int i = 0`) reference a variable by name.
                    if (auto ref = dynamic_cast<const ref_obj*>(assign->Lhs())) {
                        lhs_name = std::string(ref->VpiName());
                    } else {
                        // ref_var inherits from `variables` not `ref_obj`; use
                        // base `any` interface for the name.
                        lhs_name = std::string(assign->Lhs()->VpiName());
                    }
                } else if (lhs_type == vpiHierPath) {
                    // Struct-member write on a function LOCAL
                    // (`res.exp_bits = ...` in fpnew_pkg::super_format):
                    // resolve the member's offset/width from the local's
                    // struct typespec and splice like a range write.
                    // Previously unhandled — super_format evaluated to 0 and
                    // every SUPER_* width localparam in fpnew_cast_multi
                    // collapsed.
                    auto hp = any_cast<const UHDM::hier_path*>(assign->Lhs());
                    if (hp && hp->Path_elems() && hp->Path_elems()->size() >= 2 &&
                        (*hp->Path_elems())[0]->UhdmType() == uhdmref_obj) {
                        auto base_r = any_cast<const ref_obj*>((*hp->Path_elems())[0]);
                        std::string bn = std::string(base_r->VpiName());
                        std::string mpath;
                        bool ok = true;
                        for (size_t t = 1; t < hp->Path_elems()->size(); t++) {
                            if ((*hp->Path_elems())[t]->UhdmType() != uhdmref_obj) {
                                ok = false;
                                break;
                            }
                            if (t > 1) mpath += ".";
                            mpath += std::string((*hp->Path_elems())[t]->VpiName());
                        }
                        const UHDM::typespec* bts = nullptr;
                        if (auto ag = base_r->Actual_group()) {
                            const UHDM::ref_typespec* rt = nullptr;
                            if (auto sv = dynamic_cast<const UHDM::struct_var*>(ag)) rt = sv->Typespec();
                            else if (auto lv = dynamic_cast<const UHDM::logic_var*>(ag)) rt = lv->Typespec();
                            else if (auto io = dynamic_cast<const UHDM::io_decl*>(ag)) rt = io->Typespec();
                            if (rt) bts = rt->Actual_typespec();
                        }
                        int moff = 0, mw = 0;
                        if (ok && bts && local_vars.count(bn) &&
                            calculate_struct_member_offset(bts, mpath,
                                                           current_instance,
                                                           moff, mw) &&
                            mw > 0) {
                            lhs_name = bn;
                            lhs_is_range = true;
                            lhs_range_offset = moff;
                            lhs_range_width = mw;
                        }
                    }
                } else if (lhs_type == vpiPartSelect) {
                    // `instr[6:0] = OPCODE_OP_IMM` — constant-range write to a
                    // function local.  Previously unhandled: lhs_name stayed
                    // empty, the write was silently dropped, and the function
                    // returned its zero seed (Pavona/Ibex compressed_decoder's
                    // cm_zero_a0/cm_ret_ra — zero-arg, so const-folded —
                    // emitted 32'h0 instead of `li a0,0` / `ret`).
                    const part_select* ps = any_cast<const part_select*>(assign->Lhs());
                    lhs_name = std::string(!ps->VpiName().empty() ? ps->VpiName()
                                                                  : ps->VpiDefName());
                    RTLIL::Const lval = evaluate_single_operand(
                        any_cast<const expr*>(ps->Left_range()), local_vars);
                    RTLIL::Const rval = evaluate_single_operand(
                        any_cast<const expr*>(ps->Right_range()), local_vars);
                    if (!lhs_name.empty() && lval.size() > 0 && rval.size() > 0) {
                        int l = lval.as_int(), r = rval.as_int();
                        lhs_is_range = true;
                        lhs_range_offset = std::min(l, r);
                        lhs_range_width = std::abs(l - r) + 1;
                        // A local with no declaration initializer is not yet
                        // in local_vars; materialize it at its declared width
                        // so the splice has a target.
                        if (!local_vars.count(lhs_name) && ps->Actual_group()) {
                            int w = get_width(ps->Actual_group(), current_instance);
                            if (w > 0)
                                local_vars[lhs_name] = RTLIL::Const(0, w);
                        }
                    } else {
                        // Non-constant range: cannot const-evaluate this
                        // write; drop the statement (pre-existing behaviour).
                        lhs_name.clear();
                    }
                } else if (lhs_type == vpiBitSelect) {
                    const bit_select* bs = any_cast<const bit_select*>(assign->Lhs());
                    lhs_name = std::string(bs->VpiName());
                    is_bit_select = true;
                    if (bs->VpiIndex()) {
                        RTLIL::Const idx_val = evaluate_single_operand(bs->VpiIndex(), local_vars);
                        bit_index = idx_val.as_int();
                    }
                    // Detect array-element write: `state[i] = <value>`.
                    // A packed multi-dim local that is a plain bit_var /
                    // logic_var (`bit [N-1:0][15:0] list`) is registered by
                    // the generic branch of register_function_local with its
                    // inner element width, but this gate keyed on the
                    // variable KIND and refused it -- so `list[i] = chunk`
                    // still wrote ONE bit (rggen_or_reducer's reduction
                    // schedule became a bitmask).  A registered width > 1
                    // means an element write, whatever the kind.
                    if ((((bs->Actual_group() &&
                           (bs->Actual_group()->UhdmType() == uhdmarray_var ||
                            bs->Actual_group()->UhdmType() == uhdmpacked_array_var)) ||
                          array_local_unpacked_names.count(lhs_name)) &&
                         array_local_element_widths.count(lhs_name)) ||
                        (array_local_element_widths.count(lhs_name) &&
                         array_local_element_widths[lhs_name] > 1)) {
                        lhs_is_array_element = true;
                        lhs_array_element_width = array_local_element_widths[lhs_name];
                        int slot = array_local_slot(lhs_name, bit_index);
                        // Out of range: an offset every bit of which is
                        // dropped by the splice below.
                        lhs_array_offset = slot < 0 ? INT_MIN / 2
                                                    : slot * lhs_array_element_width;
                    }
                } else if (assign->Lhs()->VpiType() == vpiVarSelect) {
                    // `state[i][j]` — element `i`, bit `j` within the element.
                    const var_select* vs = any_cast<const var_select*>(assign->Lhs());
                    lhs_name = std::string(vs->VpiName());
                    std::vector<int> nd_idx;
                    int nd_flat = 0;
                    bool nd_hit = false;
                    if (array_local_unpacked_dims.count(lhs_name) && vs->Exprs()) {
                        auto& dims = array_local_unpacked_dims.at(lhs_name);
                        if (vs->Exprs()->size() == dims.size()) {
                            for (auto e : *vs->Exprs())
                                nd_idx.push_back(evaluate_single_operand(e, local_vars).as_int());
                            nd_hit = flat_unpacked_index(dims, nd_idx, nd_flat);
                        }
                    }
                    if (nd_hit) {
                        // `p[r][i] = v` on a multi-dim unpacked local: a whole
                        // element write at the flat element index.
                        lhs_is_array_element = true;
                        lhs_array_element_width = array_local_element_widths[lhs_name];
                        lhs_array_offset = nd_flat * lhs_array_element_width;
                        bit_index = nd_flat;
                    } else if (((vs->Actual_group() &&
                                 vs->Actual_group()->UhdmType() == uhdmarray_var) ||
                                array_local_unpacked_names.count(lhs_name)) &&
                        array_local_element_widths.count(lhs_name) &&
                        vs->Exprs() && vs->Exprs()->size() == 2) {
                        RTLIL::Const i0 = evaluate_single_operand((*vs->Exprs())[0], local_vars);
                        RTLIL::Const i1 = evaluate_single_operand((*vs->Exprs())[1], local_vars);
                        int elem_w = array_local_element_widths[lhs_name];
                        lhs_is_array_bit = true;
                        lhs_array_bit_offset = i0.as_int() * elem_w + i1.as_int();
                    } else if (array_local_element_widths.count(lhs_name) &&
                               vs->Exprs() && vs->Exprs()->size() == 2) {
                        // `result[i][j]` / `result[i][hi:lo]` on a packed
                        // multi-dim local (BitSelectPartSelectInFunction).
                        int elem_w = array_local_element_widths[lhs_name];
                        int base = evaluate_single_operand((*vs->Exprs())[0], local_vars).as_int() * elem_w;
                        const UHDM::any* e1 = (*vs->Exprs())[1];
                        if (e1->VpiType() == vpiPartSelect) {
                            auto ps = any_cast<const part_select*>(e1);
                            int l = evaluate_single_operand(any_cast<const expr*>(ps->Left_range()), local_vars).as_int();
                            int r = evaluate_single_operand(any_cast<const expr*>(ps->Right_range()), local_vars).as_int();
                            lhs_is_range = true;
                            lhs_range_offset = base + std::min(l, r);
                            lhs_range_width = std::abs(l - r) + 1;
                        } else {
                            lhs_is_array_bit = true;
                            lhs_array_bit_offset = base +
                                evaluate_single_operand(e1, local_vars).as_int();
                        }
                    }
                } else if (dynamic_cast<const UHDM::variables*>(assign->Lhs())) {
                    // The LHS is the variable itself (a declaration initializer
                    // `logic [4:0][1:0] c = 10'h100` stores the var, not a
                    // ref_obj) — treat as a full-variable assignment so the init
                    // value lands in local_vars (SelectGivenBySelectOnParameterInFunction).
                    lhs_name = std::string(assign->Lhs()->VpiName());
                }
            }

            // Evaluate RHS
            RTLIL::Const rhs_value;
            if (assign->Rhs()) {
                if (assign->Rhs()->VpiType() == vpiOperation) {
                    const operation* op = any_cast<const operation*>(assign->Rhs());
                    rhs_value = evaluate_operation_const(op, local_vars);
                } else if (assign->Rhs()->VpiType() == vpiConstant) {
                    const constant* c = any_cast<const constant*>(assign->Rhs());
                    RTLIL::SigSpec sig = import_constant(c);
                    if (sig.is_fully_const()) {
                        rhs_value = sig.as_const();
                    }
                } else if (assign->Rhs()->VpiType() == vpiRefObj) {
                    const ref_obj* ref = any_cast<const ref_obj*>(assign->Rhs());
                    std::string var_name = std::string(ref->VpiName());
                    if (local_vars.count(var_name)) {
                        rhs_value = local_vars[var_name];
                    } else {
                        // Not a local — could be an enum const or package parameter.
                        rhs_value = evaluate_single_operand(ref, local_vars);
                    }
                } else if (assign->Rhs()->VpiType() == vpiFuncCall) {
                    const func_call* fc = any_cast<const func_call*>(assign->Rhs());
                    rhs_value = evaluate_recursive_function_call(fc, local_vars);
                } else {
                    // Everything else evaluate_single_operand knows: bit/var/
                    // part-selects, hier_paths, and crucially sys_func_calls —
                    // `res = unsigned'(maximum(...))` reaches Surelog's UHDM as
                    // a $unsigned sys_func_call wrapping the func_call, and the
                    // old routing left rhs_value EMPTY (fpnew multifmt LANE
                    // widths folded to 0 and `[LANE_WIDTH-1:0]` crashed on a
                    // negative extract).
                    rhs_value = evaluate_single_operand(assign->Rhs(), local_vars);
                }
            }

            // Compound assignment (`res[i] |= x`, `acc += x`): combine the RHS
            // with the CURRENT target value before storing.  The executor
            // previously ignored VpiOpType and stored the bare RHS — inside
            // fpnew_pkg::get_conv_lane_int_formats' (ifmt, fmt) double loop
            // the LAST fmt iteration clobbered the accumulated |= bits, so
            // only the int format matching the final fp format survived
            // (IntFmtConfig stamped 0010 instead of 1111).
            if (int aop = assign->VpiOpType();
                aop != 0 && !lhs_name.empty() && local_vars.count(lhs_name) &&
                rhs_value.size() > 0) {
                RTLIL::Const cur;
                bool have_cur = false;
                if (is_bit_select) {
                    RTLIL::Const& t = local_vars[lhs_name];
                    if (bit_index >= 0 && bit_index < t.size()) {
                        cur = RTLIL::Const(t[bit_index] == RTLIL::S1 ? 1 : 0, 1);
                        have_cur = true;
                    }
                } else if (!lhs_is_array_element && !lhs_is_range &&
                           !lhs_is_array_bit) {
                    cur = local_vars[lhs_name];
                    have_cur = true;
                }
                if (have_cur) {
                    int w = std::max(cur.size(), rhs_value.size());
                    auto bit_at = [](const RTLIL::Const& c, int i) {
                        return i < c.size() && c[i] == RTLIL::S1;
                    };
                    auto bitwise = [&](char op) {
                        RTLIL::Const r(0, w);
                        for (int b = 0; b < w; b++) {
                            bool x = bit_at(cur, b), y = bit_at(rhs_value, b);
                            bool v = op == '|' ? (x || y)
                                   : op == '&' ? (x && y) : (x != y);
                            r.set(b, v ? RTLIL::S1 : RTLIL::S0);
                        }
                        return r;
                    };
                    switch (aop) {
                        case vpiBitOrOp:  rhs_value = bitwise('|'); break;
                        case vpiBitAndOp: rhs_value = bitwise('&'); break;
                        case vpiBitXorOp: rhs_value = bitwise('^'); break;
                        case vpiAddOp:
                            rhs_value = RTLIL::Const(
                                (long long)cur.as_int() + rhs_value.as_int(), w);
                            break;
                        case vpiSubOp:
                            rhs_value = RTLIL::Const(
                                (long long)cur.as_int() - rhs_value.as_int(), w);
                            break;
                        case vpiMultOp:
                            rhs_value = RTLIL::Const(
                                (long long)cur.as_int() * rhs_value.as_int(), w);
                            break;
                        default: break;
                    }
                }
            }

            // Perform assignment
            if (!lhs_name.empty()) {
                if (lhs_is_array_element) {
                    // `state[i] = rhs` on a flattened array: splice
                    // `element_width` bits of rhs at `i * element_width`.
                    if (local_vars.count(lhs_name)) {
                        RTLIL::Const& target = local_vars[lhs_name];
                        int ew = lhs_array_element_width;
                        for (int b = 0; b < ew; b++) {
                            int dst = lhs_array_offset + b;
                            if (dst < 0 || dst >= target.size()) continue;
                            RTLIL::State bit = (b < rhs_value.size()) ? rhs_value[b] : RTLIL::S0;
                            target.set(dst, bit);
                        }
                    }
                    uhdm_trace("    Assigned %s[%d] (element @bit %d, w=%d) = %s\n",
                        lhs_name.c_str(), bit_index, lhs_array_offset, lhs_array_element_width,
                        rhs_value.size() > 0 ? rhs_value.as_string().c_str() : "(empty)");
                } else if (lhs_is_range) {
                    // `result[i][hi:lo] = rhs` — splice rhs into the bit range.
                    // Never splice an EMPTY rhs (a failed evaluation): that
                    // would zero the range instead of leaving it unchanged.
                    if (rhs_value.size() > 0 && local_vars.count(lhs_name)) {
                        RTLIL::Const& target = local_vars[lhs_name];
                        for (int b = 0; b < lhs_range_width; b++) {
                            int dst = lhs_range_offset + b;
                            if (dst >= 0 && dst < target.size())
                                target.set(dst, b < (int)rhs_value.size() ? rhs_value[b] : RTLIL::S0);
                        }
                    }
                    uhdm_trace("    Assigned %s [%d +: %d] = %s\n", lhs_name.c_str(),
                        lhs_range_offset, lhs_range_width,
                        rhs_value.size() > 0 ? rhs_value.as_string().c_str() : "(empty)");
                } else if (lhs_is_array_bit) {
                    // `state[i][j] = rhs[0]` on a flattened array.
                    if (local_vars.count(lhs_name)) {
                        RTLIL::Const& target = local_vars[lhs_name];
                        if (lhs_array_bit_offset >= 0 && lhs_array_bit_offset < target.size())
                            target.set(lhs_array_bit_offset,
                                       rhs_value.is_fully_zero() ? RTLIL::S0 : RTLIL::S1);
                    }
                    uhdm_trace("    Assigned %s @bit %d = %s\n", lhs_name.c_str(), lhs_array_bit_offset,
                        rhs_value.size() > 0 ? rhs_value.as_string().c_str() : "(empty)");
                } else if (is_bit_select) {
                    // Bit-select assignment: update specific bit of the variable
                    if (local_vars.count(lhs_name)) {
                        RTLIL::Const& target = local_vars[lhs_name];
                        if (bit_index >= 0 && bit_index < target.size()) {
                            target.set(bit_index, rhs_value.is_fully_zero() ? RTLIL::S0 : RTLIL::S1);
                        }
                    } else {
                        // lhs_name is not a function-local variable — it's a module-level
                        // signal (e.g. an output reg written as a side effect).  Record
                        // the write in const_eval_module_writes for later application.
                        auto& slot = const_eval_module_writes[lhs_name];
                        if (bit_index >= (int)slot.size())
                            slot.resize(bit_index + 1, -1);
                        slot[bit_index] = rhs_value.is_fully_zero() ? 0 : 1;
                    }
                    uhdm_trace("    Assigned %s[%d] = %s\n", lhs_name.c_str(), bit_index,
                        rhs_value.size() > 0 ? rhs_value.as_string().c_str() : "(empty)");
                } else if (rhs_value.size() > 0 || !local_vars.count(lhs_name)) {
                    // Never clobber a tracked value with an EMPTY one (a
                    // failed RHS evaluation): keeping the previous value
                    // matches the pre-existing behaviour of not executing the
                    // statement, instead of poisoning every later use.
                    // Size the value to the DECLARED width of a block local:
                    // `reg [DATA_WIDTH-1:0] data_val; data_val = 0;` took the
                    // 64-bit literal as its new width, the following
                    // `data_val[i] = ...` bit writes landed in the low bits,
                    // and `{data_val, state_val}` grew to 128 bits — the
                    // function result kept only its low bits and the data
                    // half of verilog-ethernet lfsr's REVERSE masks was lost.
                    auto dw = local_declared_widths.find(lhs_name);
                    if (dw != local_declared_widths.end() && rhs_value.size() > 0 &&
                        rhs_value.size() != dw->second) {
                        bool sgn = (rhs_value.flags & RTLIL::CONST_FLAG_SIGNED) != 0;
                        RTLIL::Const rv = rhs_value;
                        if (rv.size() > dw->second)
                            rv = rv.extract(0, dw->second);
                        if (rv.size() < dw->second) {
                            std::vector<RTLIL::State> bits(rv.begin(), rv.end());
                            RTLIL::State fill = sgn && !bits.empty() ? bits.back() : RTLIL::S0;
                            bits.resize(dw->second, fill);
                            rv = RTLIL::Const(bits);
                        }
                        rhs_value = rv;
                    }
                    local_vars[lhs_name] = rhs_value;
                    uhdm_trace("    Assigned %s = %s\n", lhs_name.c_str(),
                        rhs_value.size() > 0 ? rhs_value.as_string().c_str() : "(empty)");
                }
            }

            return rhs_value;
        }
        
        case vpiIf: {
            // if without else: use if_stmt class
            const if_stmt* is = any_cast<const if_stmt*>(stmt);

            RTLIL::Const cond_value;
            if (is->VpiCondition()) {
                if (is->VpiCondition()->VpiType() == vpiOperation) {
                    const operation* op = any_cast<const operation*>(is->VpiCondition());
                    cond_value = evaluate_operation_const(op, local_vars);
                } else {
                    // Handles refs, bit/part-selects, hier_paths, constants —
                    // `if (cfg[i])` (fpnew_pkg max_fp_width) fell through the
                    // old ref-only branch, left cond_value EMPTY, and the body
                    // never ran, so every enabled-format width folded to 0.
                    cond_value = evaluate_single_operand(is->VpiCondition(), local_vars);
                }
            }

            if (!cond_value.is_fully_zero()) {
                if (is->VpiStmt()) {
                    return evaluate_function_stmt(is->VpiStmt(), local_vars, func_name);
                }
            }
            break;
        }

        case vpiIfElse: {
            const if_else* ie = any_cast<const if_else*>(stmt);

            RTLIL::Const cond_value;
            if (ie->VpiCondition()) {
                if (ie->VpiCondition()->VpiType() == vpiOperation) {
                    const operation* op = any_cast<const operation*>(ie->VpiCondition());
                    cond_value = evaluate_operation_const(op, local_vars);
                } else {
                    // Same as vpiIf: bit/part-selects etc. must evaluate, not
                    // silently read as empty/false.
                    cond_value = evaluate_single_operand(ie->VpiCondition(), local_vars);
                }
            }

            if (!cond_value.is_fully_zero()) {
                if (ie->VpiStmt()) {
                    return evaluate_function_stmt(ie->VpiStmt(), local_vars, func_name);
                }
            } else {
                if (ie->VpiElseStmt()) {
                    return evaluate_function_stmt(ie->VpiElseStmt(), local_vars, func_name);
                }
            }
            break;
        }
        
        case vpiBegin:
        case vpiNamedBegin: {
            // Both begin and named_begin blocks create a new scope where variables can shadow outer ones
            // Create a copy of local_vars for this block's scope
            std::map<std::string, RTLIL::Const> block_vars = local_vars;
            
            // Track which variables are local to this block (for scope management)
            std::set<std::string> local_only_vars;
            
            // Handle both begin and named_begin blocks
            VectorOfvariables* block_variables = nullptr;
            if (stmt->VpiType() == vpiNamedBegin) {
                const named_begin* nbg = any_cast<const named_begin*>(stmt);
                if (nbg) {
                    block_variables = nbg->Variables();
                    if (!nbg->VpiName().empty()) {
                        uhdm_trace("    Entering named block: %s\n", std::string(nbg->VpiName()).c_str());
                    }
                }
            } else {
                const begin* bg = any_cast<const begin*>(stmt);
                if (bg) {
                    block_variables = bg->Variables();
                }
            }
            
            // Process local variable declarations (applies to both begin and named_begin)
            if (block_variables) {
                for (auto var : *block_variables) {
                    std::string var_name = std::string(var->VpiName());
                    int width = declare_function_local(var, block_vars);

                    // Initialize the local variable to 0
                    block_vars[var_name] = RTLIL::Const(0, width);
                    local_only_vars.insert(var_name);
                    if (width > 0) local_declared_widths[var_name] = width;
                    uhdm_trace("    Declared local variable %s in block scope (width=%d, shadows outer scope)\n",
                        var_name.c_str(), width);
                }
            }
            
            // Execute all statements in the block
            VectorOfany* stmts = begin_block_stmts(stmt);
            if (stmts) {
                RTLIL::Const last_result;
                for (auto s : *stmts) {
                    last_result = evaluate_function_stmt(s, block_vars, func_name);
                    // A break/continue stops executing the rest of this block;
                    // the enclosing loop consumes the flag.
                    if (func_loop_break_ || func_loop_continue_) break;
                }

                // Copy any updates to non-local variables back to the parent scope
                // Local variables declared in this block should not affect the parent scope
                for (auto& [name, value] : block_vars) {
                    if (local_only_vars.find(name) == local_only_vars.end()) {
                        // This variable is not local to this block, update parent scope
                        local_vars[name] = value;
                    }
                }
                
                return last_result;
            }
            break;
        }

        case vpiFor: {
            // for_stmt at function compile-time evaluation: run init, then
            // loop while condition holds, executing body and increment each
            // iteration.  Each statement re-uses the same `local_vars` so
            // updates to the loop variable persist across iterations.
            const for_stmt* fs = any_cast<const for_stmt*>(stmt);
            if (!fs) break;
            // Surelog populates either `VpiForInitStmt()` (single) or
            // `VpiForInitStmts()` (vector); same for inc.  Cover both.
            auto run_init_inc = [&](const any* single, VectorOfany* vec) {
                if (single) evaluate_function_stmt(single, local_vars, func_name);
                else if (vec) for (auto s : *vec) evaluate_function_stmt(s, local_vars, func_name);
            };
            run_init_inc(fs->VpiForInitStmt(), fs->VpiForInitStmts());
            RTLIL::Const last_result;
            const int max_iterations = 100000;
            int iterations = 0;
            while (iterations < max_iterations) {
                RTLIL::Const cond_value;
                if (fs->VpiCondition()) {
                    if (fs->VpiCondition()->VpiType() == vpiOperation) {
                        const operation* op = any_cast<const operation*>(fs->VpiCondition());
                        cond_value = evaluate_operation_const(op, local_vars);
                    } else {
                        cond_value = evaluate_single_operand(fs->VpiCondition(), local_vars);
                    }
                }
                uhdm_trace("    for cond = %s\n", cond_value.as_string().c_str());
                if (cond_value.size() == 0 || cond_value.is_fully_zero()) break;
                if (fs->VpiStmt())
                    last_result = evaluate_function_stmt(fs->VpiStmt(), local_vars, func_name);
                if (func_loop_break_) { func_loop_break_ = false; break; }
                if (func_loop_continue_) func_loop_continue_ = false;  // fall through to inc
                run_init_inc(fs->VpiForIncStmt(), fs->VpiForIncStmts());
                iterations++;
            }
            if (iterations >= max_iterations) {
                log_warning("For loop iteration limit (%d) reached in compile-time evaluation of function '%s'\n",
                            max_iterations, func_name.c_str());
            }
            return last_result;
        }

        case vpiWhile: {
            const while_stmt* ws = any_cast<const while_stmt*>(stmt);
            if (!ws) break;

            RTLIL::Const last_result;
            int iterations = 0;
            const int max_iterations = 10000;

            while (iterations < max_iterations) {
                // Evaluate condition
                RTLIL::Const cond_value;
                if (ws->VpiCondition()) {
                    if (ws->VpiCondition()->VpiType() == vpiOperation) {
                        const operation* op = any_cast<const operation*>(ws->VpiCondition());
                        cond_value = evaluate_operation_const(op, local_vars);
                    } else {
                        cond_value = evaluate_single_operand(ws->VpiCondition(), local_vars);
                    }
                }

                if (mode_debug) log("    while cond = %s\n", cond_value.as_string().c_str());
                if (cond_value.is_fully_zero()) break;

                // Execute body
                if (ws->VpiStmt()) {
                    last_result = evaluate_function_stmt(ws->VpiStmt(), local_vars, func_name);
                }
                if (func_loop_break_) { func_loop_break_ = false; break; }
                if (func_loop_continue_) func_loop_continue_ = false;
                iterations++;
            }

            if (iterations >= max_iterations) {
                log_warning("While loop iteration limit (%d) reached in compile-time evaluation of function '%s'\n",
                           max_iterations, func_name.c_str());
            }

            return last_result;
        }

        case vpiRepeat: {
            const UHDM::repeat* rp = any_cast<const UHDM::repeat*>(stmt);
            if (!rp) break;

            // Evaluate repeat count
            RTLIL::Const count_value;
            if (rp->VpiCondition()) {
                count_value = evaluate_single_operand(rp->VpiCondition(), local_vars);
            }

            int repeat_count = count_value.as_int();
            if (repeat_count < 0) repeat_count = 0;

            const int max_count = 10000;
            if (repeat_count > max_count) {
                log_warning("Repeat count (%d) exceeds limit (%d) in compile-time evaluation of function '%s'\n",
                           repeat_count, max_count, func_name.c_str());
                repeat_count = max_count;
            }

            RTLIL::Const last_result;
            for (int i = 0; i < repeat_count; i++) {
                if (rp->VpiStmt()) {
                    last_result = evaluate_function_stmt(rp->VpiStmt(), local_vars, func_name);
                }
                if (func_loop_break_) { func_loop_break_ = false; break; }
                if (func_loop_continue_) func_loop_continue_ = false;
            }

            return last_result;
        }

        case vpiCase: {
            // `case (sel) ... endcase` inside a function body was UNHANDLED —
            // it fell through to the default `return RTLIL::Const()`, so a
            // case-over-enum lookup function (fpnew_pkg::fp_width) evaluated
            // to 0 for EVERY input, poisoning the whole
            // get_conv_lane_int_formats chain (IntFmtConfig stamped 0000 and
            // fpnew_opgroup_multifmt_slice's cast lanes collapsed).
            const case_stmt* cs = any_cast<const case_stmt*>(stmt);
            if (!cs || !cs->VpiCondition()) return RTLIL::Const();
            RTLIL::Const sel;
            if (cs->VpiCondition()->VpiType() == vpiOperation)
                sel = evaluate_operation_const(
                    any_cast<const operation*>(cs->VpiCondition()), local_vars);
            else
                sel = evaluate_single_operand(cs->VpiCondition(), local_vars);
            if (sel.size() == 0) return RTLIL::Const();
            const case_item* def_item = nullptr;
            if (cs->Case_items()) {
                for (auto item : *cs->Case_items()) {
                    const case_item* ci = any_cast<const case_item*>(item);
                    if (!ci) continue;
                    if (!ci->VpiExprs() || ci->VpiExprs()->empty()) {
                        def_item = ci;
                        continue;
                    }
                    for (auto le : *ci->VpiExprs()) {
                        RTLIL::Const lv;
                        if (le->VpiType() == vpiOperation)
                            lv = evaluate_operation_const(
                                any_cast<const operation*>(le), local_vars);
                        else
                            lv = evaluate_single_operand(le, local_vars);
                        if (lv.size() > 0 && case_const_matches(cs, sel, lv)) {
                            RTLIL::Const av = ci->Stmt()
                                ? evaluate_function_stmt(ci->Stmt(),
                                                         local_vars, func_name)
                                : RTLIL::Const();
                            return av;
                        }
                    }
                }
            }
            if (def_item && def_item->Stmt())
                return evaluate_function_stmt(def_item->Stmt(), local_vars,
                                              func_name);
            return RTLIL::Const();
        }

        case vpiBreak:
        case vpiContinue: {
            // VHDL `exit when c` / `next when c`: the condition is on the
            // statement, and the jump happens only when it holds.
            const expr* cond = stmt->VpiType() == vpiBreak
                                   ? any_cast<const break_stmt*>(stmt)->Condition()
                                   : any_cast<const continue_stmt*>(stmt)->Condition();
            if (cond) {
                RTLIL::Const c = cond->VpiType() == vpiOperation
                                     ? evaluate_operation_const(any_cast<const operation*>(cond), local_vars)
                                     : evaluate_single_operand(cond, local_vars);
                if (!c.as_bool()) return RTLIL::Const();
            }
            if (stmt->VpiType() == vpiBreak) func_loop_break_ = true;
            else func_loop_continue_ = true;
            return RTLIL::Const();
        }

        case vpiReturn: {
            // `return <expr>` — set the function's result variable (named after
            // the function) so evaluate_function_call picks it up.  Was
            // unhandled, so a function whose value comes via `return x` (rather
            // than `func = x`) evaluated to 0 (BreakWhile/ContinueWhile/...).
            const return_stmt* rs = any_cast<const return_stmt*>(stmt);
            if (rs && rs->VpiCondition()) {
                RTLIL::Const v;
                if (rs->VpiCondition()->VpiType() == vpiOperation)
                    v = evaluate_operation_const(
                            any_cast<const operation*>(rs->VpiCondition()), local_vars);
                else
                    v = evaluate_single_operand(rs->VpiCondition(), local_vars);
                local_vars[func_name] = v;
                return v;
            }
            return RTLIL::Const();
        }
    }

    return RTLIL::Const();
}

// Helper to evaluate operations with constant values
// Helper: evaluate a single operand in compile-time context
RTLIL::Const UhdmImporter::evaluate_single_operand(const any* operand,
                                                    const std::map<std::string, RTLIL::Const>& local_vars) {
    if (!operand) return RTLIL::Const();
    RTLIL::Const val;
    if (operand->VpiType() == vpiConstant) {
        const constant* c = any_cast<const constant*>(operand);
        RTLIL::SigSpec sig = import_constant(c);
        if (sig.is_fully_const()) {
            val = sig.as_const();
        }
    } else if (operand->VpiType() == vpiRefObj) {
        const ref_obj* ref = any_cast<const ref_obj*>(operand);
        std::string var_name = std::string(ref->VpiName());
        if (local_vars.count(var_name)) {
            val = local_vars.at(var_name);
        } else if (ref->Actual_group() &&
                   ref->Actual_group()->UhdmType() == uhdmenum_const) {
            // Enum constant (e.g. `return MuBi4Hi;`) — resolve its literal value.
            const enum_const* ec = any_cast<const enum_const*>(ref->Actual_group());
            int w = ec->VpiSize() > 0 ? ec->VpiSize() : 32;
            val = RTLIL::Const(parse_vpi_value_to_int(std::string(ec->VpiValue())), w);
        } else if (ref->Actual_group() && ref->Actual_group()->VpiType() == vpiParameter) {
            // Module parameter: prefer the module's already-imported (and
            // possibly re-derived) value — the UHDM parameter's VpiValue can
            // be a stale Surelog stamp (fpnew_cast_multi's SUPER_EXP_BITS
            // arrived as the garbage 0 inside `maximum(SUPER_EXP_BITS, ..)`
            // and INT_EXP_WIDTH folded to 9 instead of 12).
            const parameter* param = any_cast<const parameter*>(ref->Actual_group());
            RTLIL::IdString vpid = uid(RTLIL::escape_id(var_name));
            if (module && module->parameter_default_values.count(vpid) &&
                module->parameter_default_values.at(vpid).size() > 0) {
                return module->parameter_default_values.at(vpid);
            }
            if (param && !param->VpiValue().empty()) {
                std::string val_str = std::string(param->VpiValue());
                size_t colon_pos = val_str.find(':');
                if (colon_pos != std::string::npos) {
                    std::string type_part = val_str.substr(0, colon_pos);
                    std::string value_part = val_str.substr(colon_pos + 1);
                    if (type_part == "HEX") {
                        val = RTLIL::Const::from_string(value_part);
                    } else if (type_part == "BIN") {
                        val = RTLIL::Const::from_string(value_part);
                    } else {
                        val = RTLIL::Const(std::stol(value_part), 32);
                    }
                }
            }
        } else if (module && !ref->Actual_group() &&
                   module->parameter_default_values.count(uid(RTLIL::escape_id(var_name))) &&
                   module->parameter_default_values.at(uid(RTLIL::escape_id(var_name))).size() > 0) {
            // A reference to a MODULE parameter from inside the function
            // body that Surelog left UNBOUND (no vpiActual): `for (int i =
            // 0; i < N; ++i)` in rggen_or_reducer's get_offset_list, where N
            // is the module's own parameter.  The condition folded to 0 and
            // the loop never ran.  The module's imported value is the
            // answer, exactly as for a bound parameter above.
            val = module->parameter_default_values.at(uid(RTLIL::escape_id(var_name)));
        } else {
            // not a local, not a constant: a SIGNAL -- this evaluation is
            // not a compile-time constant (tnoc error_check() reads its
            // interface port's flit with no arguments at all)
            { const_eval_hit_signal_ = true; uhdm_trace("    const-eval touched a signal (%s)\n", operand ? std::string(operand->VpiName()).c_str() : "?"); }
        }
    } else if (operand->VpiType() == vpiOperation) {
        const operation* sub_op = any_cast<const operation*>(operand);
        val = evaluate_operation_const(sub_op, local_vars);
    } else if (operand->VpiType() == vpiFuncCall) {
        const func_call* fc = any_cast<const func_call*>(operand);
        val = evaluate_recursive_function_call(fc, local_vars);
    } else if (operand->VpiType() == vpiBitSelect) {
        // `state[i]` read.  When the base is a flattened function-local
        // unpacked array_var, return the corresponding `element_width` bits.
        const bit_select* bs = any_cast<const bit_select*>(operand);
        std::string nm = std::string(bs->VpiName());
        // Same rule as the write gate: a registered element width > 1 is an
        // element READ, whatever the variable's kind (packed multi-dim bit_var).
        if ((((bs->Actual_group() &&
               bs->Actual_group()->UhdmType() == uhdmarray_var) ||
              array_local_unpacked_names.count(nm)) ||
             (array_local_element_widths.count(nm) &&
              array_local_element_widths.at(nm) > 1)) &&
            local_vars.count(nm) &&
            array_local_element_widths.count(nm)) {
            int idx = 0;
            if (bs->VpiIndex()) {
                RTLIL::Const idx_v = evaluate_single_operand(bs->VpiIndex(), local_vars);
                idx = idx_v.as_int();
            }
            int elem_w = array_local_element_widths.at(nm);
            const RTLIL::Const& target = local_vars.at(nm);
            std::vector<RTLIL::State> bits;
            int slot = array_local_slot(nm, idx);
            for (int b = 0; b < elem_w; b++) {
                int src = slot < 0 ? -1 : slot * elem_w + b;
                bits.push_back((src >= 0 && src < target.size()) ? target[src] : RTLIL::Sx);
            }
            val = RTLIL::Const(bits);
        } else if (bs->VpiIndex() && local_vars.count(nm) &&
                   array_local_element_widths.count(nm)) {
            // `result[i]` on a packed multi-dim local: return the whole
            // inner_w-bit element, not a single bit (BitSelectPartSelectInFunction).
            RTLIL::Const idx_v = evaluate_single_operand(bs->VpiIndex(), local_vars);
            int idx = idx_v.as_int();
            int elem_w = array_local_element_widths.at(nm);
            const RTLIL::Const& target = local_vars.at(nm);
            std::vector<RTLIL::State> bits;
            for (int b = 0; b < elem_w; b++) {
                int src = idx * elem_w + b;
                bits.push_back((src >= 0 && src < target.size()) ? target[src] : RTLIL::Sx);
            }
            val = RTLIL::Const(bits);
        } else if (bs->VpiIndex() && local_vars.count(nm)) {
            // Plain bit_select on a non-array local var.  SV index → RTLIL bit
            // must honour the declared range: for an ASCENDING `[0:N-1]`
            // (fpnew_pkg's fmt_logic_t) SV index 0 is the LEFTMOST bit, i.e.
            // RTLIL bit N-1 — direct `target[idx]` silently reversed the
            // vector (cfg[FP32] read the FP16ALT bit).
            RTLIL::Const idx_v = evaluate_single_operand(bs->VpiIndex(), local_vars);
            int idx = idx_v.as_int();
            const RTLIL::Const& target = local_vars.at(nm);
            const UHDM::ref_typespec* rt = nullptr;
            if (auto e = dynamic_cast<const UHDM::expr*>(bs->Actual_group()))
                rt = e->Typespec();
            else if (auto io = dynamic_cast<const UHDM::io_decl*>(bs->Actual_group()))
                rt = io->Typespec();
            if (const UHDM::any* a = rt ? rt->Actual_typespec() : nullptr) {
                if (a->UhdmType() == uhdmlogic_typespec) {
                    auto lt = any_cast<const UHDM::logic_typespec*>(a);
                    if (lt->Ranges() && lt->Ranges()->size() == 1) {
                        auto r0 = lt->Ranges()->at(0);
                        if (r0->Left_expr() && r0->Right_expr()) {
                            int l = evaluate_single_operand(r0->Left_expr(), local_vars).as_int();
                            int r = evaluate_single_operand(r0->Right_expr(), local_vars).as_int();
                            if (l <= r)      // ascending [l:r]: SV idx → bit r-idx
                                idx = r - idx;
                            else             // descending [l:r]: SV idx → bit idx-r
                                idx = idx - r;
                        }
                    }
                }
            }
            if (idx >= 0 && idx < target.size())
                val = RTLIL::Const(std::vector<RTLIL::State>{target[idx]});
        } else if (bs->VpiIndex() && bs->Actual_group() &&
                   bs->Actual_group()->VpiType() == vpiParameter) {
            // `X[idx]` where X is a module/scope-level UNPACKED parameter array
            // (`parameter int X[1:0] = '{0,1}`).  Not in local_vars — resolve
            // the element from the parameter's array-literal value, mapping the
            // index to the operand position via the parameter's range so a
            // `[1:0]` (descending) literal `'{a,b}` gives X[1]=a, X[0]=b
            // (FunctionParam / SelectGivenBySelectOnParameterInFunction).
            const parameter* param = any_cast<const parameter*>(bs->Actual_group());
            // The array-literal value lives in Expr() or — for Surelog's usual
            // representation — in the parent param_assign's Rhs().
            const expr* val_expr = param ? param->Expr() : nullptr;
            // Function-local localparam: value is in the parent param_assign.
            if (param && !val_expr && param->VpiParent() &&
                param->VpiParent()->UhdmType() == uhdmparam_assign) {
                auto pa = any_cast<const param_assign*>(param->VpiParent());
                if (pa && pa->Rhs())
                    val_expr = any_cast<const expr*>(pa->Rhs());
            }
            // Module/scope-level parameter: the array-literal value lives in the
            // enclosing module_inst's Param_assigns(), keyed by the param name.
            if (param && !val_expr && param->VpiParent() &&
                param->VpiParent()->UhdmType() == uhdmmodule_inst) {
                auto mod = any_cast<const module_inst*>(param->VpiParent());
                if (mod && mod->Param_assigns()) {
                    for (auto pa : *mod->Param_assigns()) {
                        if (pa->Lhs() &&
                            std::string(pa->Lhs()->VpiName()) == nm && pa->Rhs()) {
                            val_expr = any_cast<const expr*>(pa->Rhs());
                            break;
                        }
                    }
                }
            }
            if (val_expr && val_expr->VpiType() == vpiOperation) {
                const operation* arr = any_cast<const operation*>(val_expr);
                RTLIL::Const idx_v = evaluate_single_operand(bs->VpiIndex(), local_vars);
                int idx = idx_v.as_int();
                // Map idx → operand position via the parameter's declared range:
                // `'{a,b}` to `[1:0]` fills X[1]=a, X[0]=b.  The range is on the
                // parameter's Left_range/Right_range (Ranges() is empty here).
                int left = idx, right = idx;
                const UHDM::range* r0 = nullptr;
                // The unpacked dimension `[1:0]` lives on the parameter's
                // array_typespec, not on its packed Left_range/Ranges.
                if (param->Typespec() && param->Typespec()->Actual_typespec()) {
                    auto ats = param->Typespec()->Actual_typespec();
                    if (ats->UhdmType() == uhdmarray_typespec) {
                        auto at = any_cast<const UHDM::array_typespec*>(ats);
                        if (at->Ranges() && !at->Ranges()->empty())
                            r0 = at->Ranges()->at(0);
                    }
                }
                if (!r0 && param->Ranges() && !param->Ranges()->empty())
                    r0 = param->Ranges()->at(0);
                if (r0 && r0->Left_expr() && r0->Right_expr()) {
                    left = evaluate_single_operand(r0->Left_expr(), local_vars).as_int();
                    right = evaluate_single_operand(r0->Right_expr(), local_vars).as_int();
                } else if (param->Left_range() && param->Right_range()) {
                    left = evaluate_single_operand(param->Left_range(), local_vars).as_int();
                    right = evaluate_single_operand(param->Right_range(), local_vars).as_int();
                }
                if (arr->Operands()) {
                    // Surelog stores assignment-pattern operands in ASCENDING
                    // index order (operand[0] = X[low]), independent of whether
                    // the range is declared `[1:0]` or `[0:1]`.
                    int k = idx - std::min(left, right);
                    if (k >= 0 && k < (int)arr->Operands()->size())
                        val = evaluate_single_operand((*arr->Operands())[k], local_vars);
                }
            }
            // `P[j]` over a PACKED parameter (`parameter logic [W-1:0] P =
            // 31'h10000001`, or an untyped one): one bit of its value.  Only
            // the unpacked array literal was handled above, so the bit read
            // as 0 and verilog-ethernet's lfsr_mask() -- `if (LFSR_POLY[j])`
            // in its Fibonacci loop -- dropped every tap (wireguard-fpga
            // lfsr, 298 diverging co-sim cycles).  The value is the one the
            // whole-parameter read uses (vpiRefObj above).
            bool unpacked_param = false;
            if (param && param->Typespec() && param->Typespec()->Actual_typespec() &&
                param->Typespec()->Actual_typespec()->UhdmType() == uhdmarray_typespec)
                unpacked_param = true;
            if (param && val.size() == 0 && !unpacked_param) {
                RTLIL::Const whole;
                RTLIL::IdString vpid = uid(RTLIL::escape_id(nm));
                if (module && module->parameter_default_values.count(vpid) &&
                    module->parameter_default_values.at(vpid).size() > 0)
                    whole = module->parameter_default_values.at(vpid);
                else if (!param->VpiValue().empty()) {
                    std::string vs = std::string(param->VpiValue());
                    size_t cp = vs.find(':');
                    if (cp != std::string::npos) {
                        std::string ty = vs.substr(0, cp), vv = vs.substr(cp + 1);
                        if (ty == "BIN")
                            whole = RTLIL::Const::from_string(vv);
                        else if (ty == "HEX") {
                            std::string bits;
                            for (char ch : vv) {
                                int d = isdigit((unsigned char)ch) ? ch - '0'
                                      : (tolower((unsigned char)ch) - 'a' + 10);
                                for (int b = 3; b >= 0; b--)
                                    bits += ((d >> b) & 1) ? '1' : '0';
                            }
                            whole = RTLIL::Const::from_string(bits);
                        } else {
                            try { whole = RTLIL::Const((int64_t)std::stoll(vv), 64); }
                            catch (...) {}
                        }
                    }
                }
                if (whole.size() > 0) {
                    int idx = evaluate_single_operand(bs->VpiIndex(), local_vars).as_int();
                    // SV index -> RTLIL bit through the packed range.
                    const UHDM::range* pr = nullptr;
                    if (param->Ranges() && !param->Ranges()->empty())
                        pr = param->Ranges()->at(0);
                    else if (param->Typespec() && param->Typespec()->Actual_typespec() &&
                             param->Typespec()->Actual_typespec()->UhdmType() == uhdmlogic_typespec) {
                        auto lt = any_cast<const UHDM::logic_typespec*>(
                            param->Typespec()->Actual_typespec());
                        if (lt->Ranges() && lt->Ranges()->size() == 1)
                            pr = lt->Ranges()->at(0);
                    }
                    if (pr && pr->Left_expr() && pr->Right_expr()) {
                        int l = evaluate_single_operand(pr->Left_expr(), local_vars).as_int();
                        int r = evaluate_single_operand(pr->Right_expr(), local_vars).as_int();
                        idx = (l <= r) ? r - idx : idx - r;
                    }
                    if (idx >= 0 && idx < whole.size())
                        val = RTLIL::Const(std::vector<RTLIL::State>{whole[idx]});
                    else
                        val = RTLIL::Const(RTLIL::State::Sx, 1);
                }
            }
        } else if (!local_vars.count(nm) &&
                   !(bs->Actual_group() && bs->Actual_group()->VpiType() == vpiParameter) &&
                   !(module && module->parameter_default_values.count(uid(RTLIL::escape_id(nm))))) {
            // A bit of a SIGNAL (`f = a[k]` over a module port): not a
            // compile-time constant.  Without this the call folded to 0 on
            // constant arguments (YosysHQ/yosys#6549's base_ref read every
            // bit of `a` as 0).
            const_eval_hit_signal_ = true;
            uhdm_trace("    const-eval touched a signal (%s)\n", nm.c_str());
        }
    } else if (operand->VpiType() == vpiVarSelect) {
        // `state[i][j]` read on a flattened function-local array_var.
        const var_select* vs = any_cast<const var_select*>(operand);
        std::string nm = std::string(vs->VpiName());
        std::vector<int> nd_idx;
        int nd_flat = 0;
        bool nd_hit = false;
        if (array_local_unpacked_dims.count(nm) && local_vars.count(nm) && vs->Exprs()) {
            auto& dims = array_local_unpacked_dims.at(nm);
            if (vs->Exprs()->size() == dims.size()) {
                for (auto e : *vs->Exprs())
                    nd_idx.push_back(evaluate_single_operand(e, local_vars).as_int());
                nd_hit = flat_unpacked_index(dims, nd_idx, nd_flat);
            }
        }
        if (nd_hit) {
            // `p[r][i]` read on a multi-dim unpacked local: the whole
            // element at the flat element index.
            int elem_w = array_local_element_widths.at(nm);
            const RTLIL::Const& target = local_vars.at(nm);
            std::vector<RTLIL::State> bits;
            for (int b = 0; b < elem_w; b++) {
                int src = nd_flat * elem_w + b;
                bits.push_back((src >= 0 && src < target.size()) ? target[src] : RTLIL::Sx);
            }
            val = RTLIL::Const(bits);
        } else if (((vs->Actual_group() &&
                     vs->Actual_group()->UhdmType() == uhdmarray_var) ||
                    array_local_unpacked_names.count(nm)) &&
            local_vars.count(nm) &&
            array_local_element_widths.count(nm) &&
            vs->Exprs() && vs->Exprs()->size() == 2) {
            RTLIL::Const i0 = evaluate_single_operand((*vs->Exprs())[0], local_vars);
            RTLIL::Const i1 = evaluate_single_operand((*vs->Exprs())[1], local_vars);
            int elem_w = array_local_element_widths.at(nm);
            int src = i0.as_int() * elem_w + i1.as_int();
            const RTLIL::Const& target = local_vars.at(nm);
            if (src >= 0 && src < target.size())
                val = RTLIL::Const(std::vector<RTLIL::State>{target[src]});
        } else if (local_vars.count(nm) && vs->Exprs() &&
                   vs->Exprs()->size() == 2 && vs->Actual_group()) {
            // `c[i][j]` on a PACKED function-local 2D array
            // (`logic [4:0][1:0] c`): c[i][j] is bit (i*inner_w + j) of the flat
            // value.  inner_w comes from the second range / Elem_typespec of the
            // var's logic_typespec (SelectGivenBySelectOnParameterInFunction).
            int inner_w = 0;
            const UHDM::ref_typespec* rt = nullptr;
            if (auto e = dynamic_cast<const UHDM::expr*>(vs->Actual_group()))
                rt = e->Typespec();
            else if (auto io = dynamic_cast<const UHDM::io_decl*>(vs->Actual_group()))
                rt = io->Typespec();   // function parameter (`state[0][1:0]`)
            const UHDM::any* a = rt ? rt->Actual_typespec() : nullptr;
            if (a && a->UhdmType() == uhdmlogic_typespec) {
                auto lt = any_cast<const UHDM::logic_typespec*>(a);
                if (lt->Ranges() && lt->Ranges()->size() >= 2) {
                    auto ri = lt->Ranges()->at(lt->Ranges()->size() - 1);
                    if (ri->Left_expr() && ri->Right_expr()) {
                        int l = evaluate_single_operand(ri->Left_expr(), local_vars).as_int();
                        int r = evaluate_single_operand(ri->Right_expr(), local_vars).as_int();
                        inner_w = std::abs(l - r) + 1;
                    }
                } else if (lt->Elem_typespec() && lt->Elem_typespec()->Actual_typespec()) {
                    inner_w = get_width_from_typespec(
                        lt->Elem_typespec()->Actual_typespec(), current_instance);
                }
            }
            if (inner_w > 0) {
                RTLIL::Const i0 = evaluate_single_operand((*vs->Exprs())[0], local_vars);
                int base = i0.as_int() * inner_w;
                const RTLIL::Const& target = local_vars.at(nm);
                const UHDM::any* e1 = (*vs->Exprs())[1];
                if (e1->VpiType() == vpiPartSelect) {
                    // `state[i][hi:lo]` — a part-select WITHIN element i.
                    auto ps = any_cast<const part_select*>(e1);
                    int l = evaluate_single_operand(any_cast<const expr*>(ps->Left_range()), local_vars).as_int();
                    int r = evaluate_single_operand(any_cast<const expr*>(ps->Right_range()), local_vars).as_int();
                    int lo = std::min(l, r), hi = std::max(l, r);
                    std::vector<RTLIL::State> bits;
                    for (int b = lo; b <= hi; b++) {
                        int src = base + b;
                        bits.push_back((src >= 0 && src < target.size()) ? target[src] : RTLIL::Sx);
                    }
                    val = RTLIL::Const(bits);
                } else {
                    RTLIL::Const i1 = evaluate_single_operand(e1, local_vars);
                    int src = base + i1.as_int();
                    if (src >= 0 && src < target.size())
                        val = RTLIL::Const(std::vector<RTLIL::State>{target[src]});
                }
            }
        }
        if (!local_vars.count(nm) &&
            !(vs->Actual_group() && vs->Actual_group()->VpiType() == vpiParameter) &&
            !(module && module->parameter_default_values.count(uid(RTLIL::escape_id(nm))))) {
            const_eval_hit_signal_ = true;   // a select of a SIGNAL (see vpiBitSelect)
            uhdm_trace("    const-eval touched a signal (%s)\n", nm.c_str());
        }
    } else if (operand->VpiType() == vpiPartSelect) {
        // `out[4:0]` read on a function-local var — extract the bit range from
        // the tracked constant (needed for `wrap = out[4:0]` in rotate's
        // compile-time index function).  Without this the part-select returns 0.
        const part_select* ps = any_cast<const part_select*>(operand);
        std::string nm = std::string(ps->VpiName());
        if (local_vars.count(nm) && ps->Left_range() && ps->Right_range()) {
            RTLIL::Const lv = evaluate_single_operand(
                any_cast<const expr*>(ps->Left_range()), local_vars);
            RTLIL::Const rv = evaluate_single_operand(
                any_cast<const expr*>(ps->Right_range()), local_vars);
            int lo = std::min(lv.as_int(), rv.as_int());
            int hi = std::max(lv.as_int(), rv.as_int());
            const RTLIL::Const& target = local_vars.at(nm);
            // Map the select through the local's DECLARED range: the indices
            // are the declaration's, not bit positions.  OpenTitan's
            // i3c_timing_pkg keeps an 'n.1' fixed-point cycle count in
            // `logic [TmCycW-1:-1] cnt` and returns `cnt[TmCycW-1:0]`, the
            // integer part -- bits 1.. of the constant, not 0.. (read as raw
            // bits, i3c_ctrl_req_gen's tcas_d2 timing came out 1 instead of 0).
            int dli = 0, dri = 0; bool have_decl = false;
            if (auto ag = ps->Actual_group()) {
                const UHDM::ref_typespec* rts = nullptr;
                if (auto v = dynamic_cast<const UHDM::variables*>(ag)) rts = v->Typespec();
                const UHDM::typespec* at = rts ? rts->Actual_typespec() : nullptr;
                const UHDM::VectorOfrange* rgs = nullptr;
                if (auto lt = dynamic_cast<const UHDM::logic_typespec*>(at))
                    if (!lt->Elem_typespec()) rgs = lt->Ranges();
                if (rgs && rgs->size() == 1) {
                    // The bounds are module-level constants (`[TmCycW-1:-1]`,
                    // a package localparam), which the local-variable
                    // evaluator does not know: fold them as the importer does.
                    auto r0 = (*rgs)[0];
                    bool saved_fcf = force_const_fold;
                    force_const_fold = true;
                    RTLIL::SigSpec dl = import_expression(any_cast<const expr*>(r0->Left_expr()));
                    RTLIL::SigSpec dr = import_expression(any_cast<const expr*>(r0->Right_expr()));
                    force_const_fold = saved_fcf;
                    if (dl.is_fully_const() && dr.is_fully_const()) {
                        dli = dl.as_const().as_int(); dri = dr.as_const().as_int();
                        have_decl = (std::abs(dli - dri) + 1 == target.size()) &&
                                    std::min(dli, dri) != 0;
                    }
                }
            }
            std::vector<RTLIL::State> bits;
            for (int b = lo; b <= hi; b++) {
                int pos = b;
                if (have_decl)
                    pos = (dli >= dri) ? (b - std::min(dli, dri))   // descending [hi:lo]
                                       : (std::max(dli, dri) - b);  // ascending  [lo:hi]
                bits.push_back((pos >= 0 && pos < target.size()) ? target[pos] : RTLIL::S0);
            }
            val = RTLIL::Const(bits);
        }
        if (!local_vars.count(nm) &&
            !(ps->Actual_group() && ps->Actual_group()->VpiType() == vpiParameter) &&
            !(module && module->parameter_default_values.count(uid(RTLIL::escape_id(nm))))) {
            const_eval_hit_signal_ = true;   // a select of a SIGNAL (see vpiBitSelect)
            uhdm_trace("    const-eval touched a signal (%s)\n", nm.c_str());
        }
    } else if (operand->VpiType() == vpiHierPath) {
        // Struct-member read of a local variable in a compile-time expression:
        // `op.imm_11_0` where `op` is a function argument bound in local_vars
        // (RISC-V decoder immediate functions).  Extract the member bits from
        // the base struct constant using the base variable's struct typespec.
        const hier_path* hp = any_cast<const hier_path*>(operand);
        // `CoproInstr[i].resp.accept`: an element of a PARAMETER that is an
        // unpacked array of structs, read while this loop is being unrolled.
        // The base is not a local variable, so the struct-member path below
        // does not apply and the read used to fall through as zero -- which is
        // how the cvxif decoders silently decoded every instruction as "not
        // mine".  The index is a loop variable, already known here, so hand it
        // to the shared resolver rather than re-importing it.
        if (hp && hp->Path_elems() && hp->Path_elems()->size() >= 2 &&
            (*hp->Path_elems())[0]->UhdmType() == uhdmbit_select) {
            auto& pe0 = *hp->Path_elems();
            std::vector<std::string> fields;
            for (size_t i = 1; i < pe0.size(); i++) {
                if (pe0[i]->UhdmType() != uhdmref_obj) { fields.clear(); break; }
                fields.push_back(std::string(pe0[i]->VpiName()));
            }
            const bit_select* pbs = any_cast<const bit_select*>(pe0[0]);
            if (!fields.empty() && pbs && pbs->VpiIndex()) {
                RTLIL::Const iv = evaluate_single_operand(pbs->VpiIndex(), local_vars);
                if (iv.size() > 0) {
                    RTLIL::SigSpec idx(iv);
                    RTLIL::SigSpec r = import_param_array_elem_field(
                        pbs, fields, nullptr, nullptr, &idx);
                    if (r.size() > 0 && r.is_fully_const())
                        return r.as_const();
                }
                // not a parameter array: an interface-array element's member
                // (`flit_if[1].flit[0].data`) -- a SIGNAL
                { const_eval_hit_signal_ = true; uhdm_trace("    const-eval touched a signal (%s)\n", operand ? std::string(operand->VpiName()).c_str() : "?"); }
            }
        }
        if (hp && hp->Path_elems() && hp->Path_elems()->size() >= 2) {
            auto& pe = *hp->Path_elems();
            std::string base = std::string(pe[0]->VpiName());
            if (!local_vars.count(base)) { const_eval_hit_signal_ = true; uhdm_trace("    const-eval touched a signal (%s)\n", operand ? std::string(operand->VpiName()).c_str() : "?"); }
            if (local_vars.count(base)) {
                const typespec* ts = nullptr;
                if (auto r0 = dynamic_cast<const ref_obj*>(pe[0]))
                    if (auto ag = r0->Actual_group()) {
                        const ref_typespec* rt = nullptr;
                        if (auto sv = dynamic_cast<const UHDM::struct_var*>(ag)) rt = sv->Typespec();
                        else if (auto lv = dynamic_cast<const UHDM::logic_var*>(ag)) rt = lv->Typespec();
                        else if (auto io = dynamic_cast<const UHDM::io_decl*>(ag)) rt = io->Typespec();
                        if (rt) ts = rt->Actual_typespec();
                    }
                std::string mpath;
                for (size_t i = 1; i < pe.size(); i++) {
                    if (i > 1) mpath += ".";
                    mpath += std::string(pe[i]->VpiName());
                }
                int off = 0, w = 0;
                if (ts && calculate_struct_member_offset(ts, mpath, nullptr, off, w) && w > 0) {
                    const RTLIL::Const& bc = local_vars.at(base);
                    std::vector<RTLIL::State> bits;
                    for (int b = 0; b < w; b++)
                        bits.push_back((off + b >= 0 && off + b < bc.size())
                                           ? bc[off + b] : RTLIL::State::S0);
                    val = RTLIL::Const(bits);
                }
            }
        }
    } else if (operand->VpiType() == vpiSysFuncCall) {
        // `$signed(x)` / `$unsigned(x)` in a compile-time expression: evaluate
        // the argument and tag the result's signedness so an enclosing cast or
        // extension sign- vs zero-extends correctly (RISC-V decoder immediate
        // functions: `imm_t'($signed({op.imm_11_0}))`).
        const sys_func_call* sfc = any_cast<const sys_func_call*>(operand);
        std::string fn = sfc ? std::string(sfc->VpiName()) : "";
        if ((fn == "$signed" || fn == "$unsigned") && sfc->Tf_call_args() &&
            !sfc->Tf_call_args()->empty()) {
            val = evaluate_single_operand((*sfc->Tf_call_args())[0], local_vars);
            if (fn == "$signed") val.flags |= RTLIL::CONST_FLAG_SIGNED;
            else                 val.flags &= ~RTLIL::CONST_FLAG_SIGNED;
        } else if (fn == "$clog2" && sfc->Tf_call_args() && !sfc->Tf_call_args()->empty()) {
            // `$clog2` inside a compile-time evaluated function body:
            // common_cells cc_pkg::idx_width's `return unsigned'($clog2(num_idx))`
            // evaluated to EMPTY here, so `HtIdxWidth = idx_width(HtCapacity)`
            // (only reached by our evaluator when Surelog could not fold the
            // argument) came out 0 and cc_id_queue's head/tail index fields
            // vanished.
            RTLIL::Const a = evaluate_single_operand((*sfc->Tf_call_args())[0], local_vars);
            if (a.size() > 0) {
                uint64_t n = (uint64_t)a.as_int();
                int r = 0;
                if (n > 1) { uint64_t v = n - 1; while (v) { v >>= 1; r++; } }
                val = RTLIL::Const(r, 32);
            }
        }
    }
    return val;
}

RTLIL::Const UhdmImporter::evaluate_operation_const(const operation* op,
                                                    const std::map<std::string, RTLIL::Const>& local_vars) {
    if (!op) return RTLIL::Const();

    int op_type = op->VpiOpType();
    auto operands = op->Operands();

    if (!operands || operands->empty()) {
        return RTLIL::Const();
    }

    // Handle ternary (vpiConditionOp) with LAZY evaluation
    // Must evaluate condition first, then only the taken branch
    if (op_type == vpiConditionOp && operands->size() >= 3) {
        RTLIL::Const cond = evaluate_single_operand((*operands)[0], local_vars);
        if (!cond.is_fully_zero()) {
            return evaluate_single_operand((*operands)[1], local_vars);
        } else {
            return evaluate_single_operand((*operands)[2], local_vars);
        }
    }

    // Evaluate operands eagerly for all other operations
    std::vector<RTLIL::Const> operand_values;
    for (auto operand : *operands) {
        operand_values.push_back(evaluate_single_operand(operand, local_vars));
    }
    
    // Arithmetic runs at the widest operand's width, 64 bits at most.  It
    // used to run at 32 bits (`as_int`), so a `longint unsigned` LCG —
    //     longint unsigned A = 2147483629, C = 2147483587, M = 2**31 - 1;
    //     rand = (A * seed + C) % M;
    // (common_cells cc_sub_per_hash's permutation generator) wrapped the
    // product at 32 bits, and `%` then divided a NEGATIVE int: every
    // table entry was wrong.  A 64-bit local's value is taken unsigned
    // (the SV expression is unsigned as soon as one operand is).
    auto arith_width = [&]() -> int {
        int w = 32;
        for (auto& v : operand_values) w = std::max(w, v.size());
        return std::min(w, 64);
    };
    auto as_u64 = [](const RTLIL::Const& c) -> uint64_t {
        uint64_t v = 0;
        for (int i = std::min(64, c.size()) - 1; i >= 0; i--)
            v = (v << 1) | (c[i] == RTLIL::State::S1 ? 1 : 0);
        return v;
    };
    auto wide_const = [](uint64_t v, int w) -> RTLIL::Const {
        RTLIL::Const c(0, w);
        for (int i = 0; i < w; i++) c.set(i, ((v >> i) & 1) ? RTLIL::State::S1 : RTLIL::State::S0);
        return c;
    };
    // Bitwise and relational operators run at the WIDER operand's width.
    // They used to go through `as_int()`, i.e. 32 bits: verilog-ethernet's
    // lfsr_mask walks `for (data_mask = {1'b1, {63{1'b0}}}; data_mask != 0;
    // data_mask >>= 1)` -- the guard read the low 32 bits of a value whose
    // only set bit is 63, saw 0 and never entered the loop, and every
    // 58-bit `lfsr_mask_state[j-1] ^ state_val` lost its upper 26 bits.
    // Narrow (<= 32-bit) operands keep the historical signed `int`
    // comparison so `integer` loop guards (`i >= 0`) still terminate.
    auto max_width = [&]() -> int {
        int w = 1;
        for (auto& v : operand_values) w = std::max(w, v.size());
        return w;
    };
    auto narrow = [&]() -> bool {
        for (auto& v : operand_values) if (v.size() > 32) return false;
        return true;
    };
    const bool opnds_signed = operands_all_signed(op);
    auto wide_bitwise = [&](RTLIL::Const (*f)(const RTLIL::Const&, const RTLIL::Const&, bool, bool, int)) {
        return f(operand_values[0], operand_values[1], opnds_signed, opnds_signed, max_width());
    };
    auto wide_compare = [&](RTLIL::Const (*f)(const RTLIL::Const&, const RTLIL::Const&, bool, bool, int)) {
        return f(operand_values[0], operand_values[1], opnds_signed, opnds_signed, 1);
    };

    // Perform the operation
    switch (op_type) {
        case vpiAddOp:
            if (operand_values.size() >= 2) {
                int w = arith_width();
                if (w > 32)
                    return wide_const(as_u64(operand_values[0]) + as_u64(operand_values[1]), w);
                int result = operand_values[0].as_int() + operand_values[1].as_int();
                return RTLIL::Const(result, 32);
            }
            break;
            
        case vpiSubOp:
            if (operand_values.size() >= 2) {
                int w = arith_width();
                if (w > 32)
                    return wide_const(as_u64(operand_values[0]) - as_u64(operand_values[1]), w);
                int result = operand_values[0].as_int() - operand_values[1].as_int();
                return RTLIL::Const(result, 32);
            }
            break;
            
        case vpiMultOp:
            if (operand_values.size() >= 2) {
                int w = arith_width();
                if (w > 32)
                    return wide_const(as_u64(operand_values[0]) * as_u64(operand_values[1]), w);
                int result = operand_values[0].as_int() * operand_values[1].as_int();
                return RTLIL::Const(result, 32);
            }
            break;
            
        case vpiBitXorOp:  // XOR operator (^)
            if (operand_values.size() >= 2) {
                RTLIL::Const result = wide_bitwise(RTLIL::const_xor);
                if (mode_debug)
                    uhdm_trace("      XOR: %s ^ %s = %s\n", operand_values[0].as_string().c_str(),
                        operand_values[1].as_string().c_str(), result.as_string().c_str());
                return result;
            }
            break;
            
        case vpiEqOp:  // ==
            if (operand_values.size() >= 2) {
                if (!narrow()) return wide_compare(RTLIL::const_eq);
                bool result = operand_values[0].as_int() == operand_values[1].as_int();
                return RTLIL::Const(result ? 1 : 0, 1);
            }
            break;
            
        case vpiLeOp:  // <=
            if (operand_values.size() >= 2) {
                if (!narrow()) return wide_compare(RTLIL::const_le);
                bool result = operand_values[0].as_int() <= operand_values[1].as_int();
                return RTLIL::Const(result ? 1 : 0, 1);
            }
            break;
            
        case vpiLtOp:  // <
            if (operand_values.size() >= 2) {
                if (!narrow()) return wide_compare(RTLIL::const_lt);
                bool result = operand_values[0].as_int() < operand_values[1].as_int();
                return RTLIL::Const(result ? 1 : 0, 1);
            }
            break;
            
        case vpiGeOp:  // >=
            if (operand_values.size() >= 2) {
                if (!narrow()) return wide_compare(RTLIL::const_ge);
                bool result = operand_values[0].as_int() >= operand_values[1].as_int();
                return RTLIL::Const(result ? 1 : 0, 1);
            }
            break;
            
        case vpiGtOp:  // >
            if (operand_values.size() >= 2) {
                if (!narrow()) return wide_compare(RTLIL::const_gt);
                bool result = operand_values[0].as_int() > operand_values[1].as_int();
                return RTLIL::Const(result ? 1 : 0, 1);
            }
            break;
            
        case vpiNeqOp:  // !=
            if (operand_values.size() >= 2) {
                if (mode_debug) log("      NEQ: %s != %s (narrow=%d)\n", operand_values[0].as_string().c_str(), operand_values[1].as_string().c_str(), narrow() ? 1 : 0);
                if (!narrow()) return wide_compare(RTLIL::const_ne);
                bool result = operand_values[0].as_int() != operand_values[1].as_int();
                return RTLIL::Const(result ? 1 : 0, 1);
            }
            break;
            
        case vpiBitNegOp:  // Bitwise negation (~)
            if (operand_values.size() >= 1) {
                int res_len = std::max(operand_values[0].size(), 1);
                RTLIL::Const result_c = RTLIL::const_not(operand_values[0], RTLIL::Const(), false, false, res_len);
                return result_c;
            }
            break;

        case vpiMinusOp:  // Unary minus (-)
            if (operand_values.size() >= 1) {
                if (operand_values[0].size() > 32)
                    return RTLIL::const_neg(operand_values[0], RTLIL::Const(), true, false, operand_values[0].size());
                int result = -operand_values[0].as_int();
                return RTLIL::Const(result, operand_values[0].size());
            }
            break;

        case vpiRShiftOp:  // Right shift (>>)
            if (operand_values.size() >= 2) {
                int res_len = std::max(operand_values[0].size(), 1);
                RTLIL::Const result_c = RTLIL::const_shr(operand_values[0], operand_values[1], false, false, res_len);
                return result_c;
            }
            break;

        case vpiLShiftOp:  // Left shift (<<)
            if (operand_values.size() >= 2) {
                int res_len = std::max(operand_values[0].size(), 1);
                RTLIL::Const result_c = RTLIL::const_shl(operand_values[0], operand_values[1], false, false, res_len);
                return result_c;
            }
            break;

        case vpiConcatOp: {  // Concatenation ({a, b, ...})
            RTLIL::Const::Builder builder;
            // Concatenation: MSB first, so iterate in reverse to build LSB-first RTLIL::Const
            for (int i = (int)operand_values.size() - 1; i >= 0; i--) {
                for (int j = 0; j < operand_values[i].size(); j++) {
                    builder.push_back(operand_values[i][j]);
                }
            }
            return builder.build();
        }

        case vpiBitAndOp:  // Bitwise AND (&)
            if (operand_values.size() >= 2)
                return wide_bitwise(RTLIL::const_and);
            break;

        case vpiBitOrOp:  // Bitwise OR (|)
            if (operand_values.size() >= 2)
                return wide_bitwise(RTLIL::const_or);
            break;

        case vpiBitXNorOp:  // Bitwise XNOR (~^)
            if (operand_values.size() >= 2)
                return wide_bitwise(RTLIL::const_xnor);
            break;

        case vpiLogAndOp:  // Logical AND (&&)
            if (operand_values.size() >= 2) {
                bool result = !operand_values[0].is_fully_zero() && !operand_values[1].is_fully_zero();
                return RTLIL::Const(result ? 1 : 0, 1);
            }
            break;

        case vpiLogOrOp:  // Logical OR (||)
            if (operand_values.size() >= 2) {
                bool result = !operand_values[0].is_fully_zero() || !operand_values[1].is_fully_zero();
                return RTLIL::Const(result ? 1 : 0, 1);
            }
            break;

        case vpiDivOp:  // Division (/)
            if (operand_values.size() >= 2) {
                int w = arith_width();
                if (w > 32) {
                    uint64_t d = as_u64(operand_values[1]);
                    if (d != 0) return wide_const(as_u64(operand_values[0]) / d, w);
                    log_warning("Division by zero in compile-time evaluation\n");
                    return RTLIL::Const(0, w);
                }
                int divisor = operand_values[1].as_int();
                if (divisor != 0) {
                    int result = operand_values[0].as_int() / divisor;
                    return RTLIL::Const(result, 32);
                }
                log_warning("Division by zero in compile-time evaluation\n");
                return RTLIL::Const(0, 32);
            }
            break;

        case vpiModOp:  // Modulus (%)
            if (operand_values.size() >= 2) {
                int w = arith_width();
                if (w > 32) {
                    uint64_t d = as_u64(operand_values[1]);
                    if (d != 0) return wide_const(as_u64(operand_values[0]) % d, w);
                    log_warning("Modulus by zero in compile-time evaluation\n");
                    return RTLIL::Const(0, w);
                }
                int divisor = operand_values[1].as_int();
                if (divisor != 0) {
                    int result = operand_values[0].as_int() % divisor;
                    return RTLIL::Const(result, 32);
                }
                log_warning("Modulus by zero in compile-time evaluation\n");
                return RTLIL::Const(0, 32);
            }
            break;

        case vpiPowerOp:  // Power (**) — fpnew_pkg::bias() = 2**(EXP_BITS-1)-1
            if (operand_values.size() >= 2) {
                int64_t base = operand_values[0].as_int();
                int64_t exp = operand_values[1].as_int();
                int64_t result;
                if (exp < 0) {
                    // Integer semantics (LRM 11.4.3): only |base|==1 survives
                    result = (base == 1)    ? 1
                             : (base == -1) ? ((exp & 1) ? -1 : 1)
                                            : 0;
                } else {
                    result = 1;
                    for (int64_t i = 0; i < exp && i < 63; i++) result *= base;
                }
                // A result that does not fit 32 bits is a 64-bit context
                // value: `longint unsigned M = 2**32;` (common_cells
                // cc_sub_per_hash's xor-stage LCG) folded to 0 and the
                // following `% M` was a "Modulus by zero" — every xor table
                // entry came out 0.  Narrower results keep the 32-bit form.
                if (result < INT32_MIN || result > (int64_t)UINT32_MAX)
                    return wide_const((uint64_t)result, 64);
                return RTLIL::Const((int)result, 32);
            }
            break;

        case vpiCastOp: {  // T'(expr) — resize the folded operand to the cast width
            if (operand_values.empty()) break;
            RTLIL::Const cv = operand_values[0];
            int target_width = 0;
            const typespec* ts = nullptr;
            if (auto rt = op->Typespec()) ts = rt->Actual_typespec();
            if (ts) {
                // Literal / parameterized size cast `N'(...)` / `WIDTH'(...)`:
                // Surelog stores the width as the integer_typespec's VpiValue.
                if (ts->VpiType() == vpiIntegerTypespec) {
                    auto its = any_cast<const integer_typespec*>(ts);
                    RTLIL::Const wc = extract_const_from_value(std::string(its->VpiValue()));
                    if (wc.size() > 0) target_width = wc.as_int();
                } else if (ts->VpiType() == vpiIntTypespec) {
                    auto its = any_cast<const int_typespec*>(ts);
                    if (its && !its->VpiName().empty()) {
                        RTLIL::Const wc = extract_const_from_value(std::string(its->VpiValue()));
                        if (wc.size() > 0) target_width = wc.as_int();
                    }
                }
                if (target_width <= 0)
                    target_width = get_width_from_typespec(const_cast<typespec*>(ts), nullptr);
            }
            if (target_width <= 0) return cv;   // unknown width: pass value through
            // Extension sign comes from the OPERAND expression ($signed/$unsigned
            // /signed typedef), matching the elaborated-path cast handler.
            bool src_signed = (cv.flags & RTLIL::CONST_FLAG_SIGNED) != 0;
            if (op->Operands() && !op->Operands()->empty())
                if (auto se = any_cast<const expr*>(op->Operands()->at(0)))
                    src_signed = is_expr_signed(se) || src_signed;
            RTLIL::State fill = (src_signed && cv.size() > 0)
                                    ? cv.back() : RTLIL::State::S0;
            cv.resize(target_width, fill);
            if (ts && is_typespec_signed(ts)) cv.flags |= RTLIL::CONST_FLAG_SIGNED;
            return cv;
        }

        case vpiMultiConcatOp: {  // Replication ({N{value}})
            // Was unsupported: `{1'b1, {DATA_WIDTH-1{1'b0}}}` folded to `1`
            // (the replication came back EMPTY and the concat swallowed it),
            // so verilog-ethernet lfsr's `for (data_mask = {1'b1, ...};
            // data_mask != 0; data_mask >>= 1)` ran ONCE with the wrong
            // mask and every CRC matrix entry was wrong (axis_gmii_tx /
            // eth_mac_1g co-sim divergences, formally invisible at seq 4).
            if (operand_values.size() >= 2) {
                int n = operand_values[0].as_int();
                if (n < 0) n = 0;
                if (n > 65536) n = 65536;
                RTLIL::Const::Builder builder;
                for (int k = 0; k < n; k++)
                    for (int j = 0; j < operand_values[1].size(); j++)
                        builder.push_back(operand_values[1][j]);
                return builder.build();
            }
            break;
        }

        default:
            log_warning("Unsupported operation type %d in compile-time evaluation\n", op_type);
            break;
    }

    return RTLIL::Const();
}

// Helper to handle recursive function calls
RTLIL::Const UhdmImporter::evaluate_recursive_function_call(const func_call* fc,
                                                           const std::map<std::string, RTLIL::Const>& parent_vars) {
    if (!fc) return RTLIL::Const();
    
    const function* func_def = fc->Function();
    if (!func_def) {
        log_warning("Function definition not found for recursive call\n");
        return RTLIL::Const();
    }
    
    // Collect argument values
    std::vector<RTLIL::Const> arg_values;
    if (fc->Tf_call_args()) {
        for (auto arg : *fc->Tf_call_args()) {
            RTLIL::Const val;
            if (arg->VpiType() == vpiConstant) {
                const constant* c = any_cast<const constant*>(arg);
                RTLIL::SigSpec sig = import_constant(c);
                if (sig.is_fully_const()) {
                    val = sig.as_const();
                }
            } else if (arg->VpiType() == vpiRefObj) {
                const ref_obj* ref = any_cast<const ref_obj*>(arg);
                std::string var_name = std::string(ref->VpiName());
                if (parent_vars.count(var_name)) {
                    val = parent_vars.at(var_name);
                } else {
                    // Enum const / package parameter — the shared resolver
                    // knows these.
                    val = evaluate_single_operand(ref, parent_vars);
                }
            } else if (arg->VpiType() == vpiOperation) {
                const operation* op = any_cast<const operation*>(arg);
                val = evaluate_operation_const(op, parent_vars);
            } else if (arg->VpiType() == vpiFuncCall) {
                const func_call* nested_fc = any_cast<const func_call*>(arg);
                val = evaluate_recursive_function_call(nested_fc, parent_vars);
            } else {
                // hier_path (`res.exp_bits` as a nested-call argument —
                // fpnew_pkg::super_format's `maximum(res.exp_bits, ...)`),
                // bit/part-selects, casts: previously DROPPED to an empty
                // value, so the accumulate-max collapsed to the last
                // iteration's operand.
                val = evaluate_single_operand(arg, parent_vars);
            }
            arg_values.push_back(val);
        }
    }
    
    // Recursively evaluate the function
    std::map<std::string, RTLIL::Const> output_params;
    return evaluate_function_call(func_def, arg_values, output_params);
}


RTLIL::SigSpec UhdmImporter::extract_function_return_value(const any* stmt, const std::string& func_name, int width) {
    if (!stmt) {
        return RTLIL::SigSpec(RTLIL::State::Sx, width);
    }
    
    // Handle different statement types
    switch (stmt->UhdmType()) {
        case uhdmassignment: {
            const assignment* assign = any_cast<const assignment*>(stmt);
            if (assign && assign->Lhs()) {
                const ref_obj* lhs = any_cast<const ref_obj*>(assign->Lhs());
                if (lhs && std::string(lhs->VpiName()) == func_name) {
                    // This is an assignment to the function name - the return value
                    if (assign->Rhs()) {
                        return import_expression(any_cast<const expr*>(assign->Rhs()));
                    }
                }
            }
            break;
        }
        case uhdmbegin:
        case uhdmnamed_begin: {
            // Look for assignments in begin/end blocks
            const begin* bg = any_cast<const begin*>(stmt);
            if (bg && bg->Stmts()) {
                for (auto s : *bg->Stmts()) {
                    RTLIL::SigSpec ret = extract_function_return_value(s, func_name, width);
                    if (!ret.is_fully_undef()) {
                        return ret;
                    }
                }
            }
            break;
        }
        case uhdmif_else: {
            // For if/else, we'd need to handle both branches
            // For now, just try to extract from the if branch
            const if_else* ie = any_cast<const if_else*>(stmt);
            if (ie && ie->VpiStmt()) {
                return extract_function_return_value(ie->VpiStmt(), func_name, width);
            }
            break;
        }
        default:
            // For other statement types, return undefined
            break;
    }
    
    return RTLIL::SigSpec(RTLIL::State::Sx, width);
}

// The protected body (a class_defn with variables) of a VHDL variable of a
// protected type, or null.
const UHDM::class_defn* vhdl_protected_class_of(const UHDM::any* v) {
    auto cv = dynamic_cast<const UHDM::class_var*>(v);
    if (!cv || !cv->Typespec()) return nullptr;
    auto ct = dynamic_cast<const UHDM::class_typespec*>(cv->Typespec()->Actual_typespec());
    if (!ct || !ct->Class_defn()) return nullptr;
    auto cd = ct->Class_defn();
    if (!cd->Variables() || cd->Variables()->empty()) return nullptr;
    return cd;
}

// Is `mc` a call of a method of a VHDL protected-type variable, with a body?
// `obj` gets the variable's name (the prefix of its state wires).
bool vhdl_protected_method_object(const UHDM::method_func_call* mc, std::string& obj) {
    if (!mc || !mc->Function() || !mc->Function()->Stmt() || !is_vhdl_source(mc)) return false;
    auto pr = dynamic_cast<const UHDM::ref_obj*>(mc->Prefix());
    if (!pr || !vhdl_protected_class_of(pr->Actual_group())) return false;
    obj = std::string(pr->VpiName());
    return !obj.empty();
}

static void vhdl_outer_vars_written_rec(const UHDM::any* st, std::set<std::string>& out,
                                        std::set<const UHDM::any*>& open, int depth) {
    if (!st || depth > 64) return;
    auto outer = [](const UHDM::any* a) {
        if (!dynamic_cast<const UHDM::variables*>(a)) return false;
        for (const UHDM::any* p = a->VpiParent(); p; p = p->VpiParent())
            if (dynamic_cast<const UHDM::task_func*>(p)) return false;
        return true;
    };
    auto rec = [&](const UHDM::any* x) { vhdl_outer_vars_written_rec(x, out, open, depth + 1); };
    switch (st->UhdmType()) {
        case UHDM::uhdmassignment: {
            const UHDM::any* l = any_cast<const UHDM::assignment*>(st)->Lhs();
            const UHDM::any* act = nullptr;
            if (auto r = dynamic_cast<const UHDM::ref_obj*>(l)) act = r->Actual_group();
            else if (auto b = dynamic_cast<const UHDM::bit_select*>(l)) act = b->Actual_group();
            else if (auto p = dynamic_cast<const UHDM::part_select*>(l)) act = p->Actual_group();
            else if (auto ip = dynamic_cast<const UHDM::indexed_part_select*>(l)) act = ip->Actual_group();
            if (act && outer(act)) out.insert(std::string(l->VpiName()));
            return;
        }
        case UHDM::uhdmbegin:
        case UHDM::uhdmnamed_begin: {
            auto stmts = st->UhdmType() == UHDM::uhdmbegin ? any_cast<const UHDM::begin*>(st)->Stmts()
                                                          : any_cast<const UHDM::named_begin*>(st)->Stmts();
            if (stmts) for (auto x : *stmts) rec(x);
            return;
        }
        case UHDM::uhdmif_stmt: rec(any_cast<const UHDM::if_stmt*>(st)->VpiStmt()); return;
        case UHDM::uhdmif_else: {
            auto ie = any_cast<const UHDM::if_else*>(st);
            rec(ie->VpiStmt());
            rec(ie->VpiElseStmt());
            return;
        }
        case UHDM::uhdmcase_stmt: {
            auto cs = any_cast<const UHDM::case_stmt*>(st);
            if (cs->Case_items()) for (auto it : *cs->Case_items()) rec(it->Stmt());
            return;
        }
        case UHDM::uhdmfor_stmt: rec(any_cast<const UHDM::for_stmt*>(st)->VpiStmt()); return;
        case UHDM::uhdmwhile_stmt: rec(any_cast<const UHDM::while_stmt*>(st)->VpiStmt()); return;
        case UHDM::uhdmrepeat: rec(any_cast<const UHDM::repeat*>(st)->VpiStmt()); return;
        case UHDM::uhdmdo_while: rec(any_cast<const UHDM::do_while*>(st)->VpiStmt()); return;
        case UHDM::uhdmtask_call: {
            // A procedure called from the body writes what ITS body writes.
            auto t = any_cast<const UHDM::task_call*>(st)->Task();
            if (t && t->Stmt() && open.insert(t).second) {
                rec(t->Stmt());
                open.erase(t);
            }
            return;
        }
        default: return;
    }
}

// The VARIABLES declared outside every subprogram (a VHDL process's
// variables) that the statements of a subprogram body ASSIGN, walked by
// statement structure only: a generic listener follows every reference out
// of the body and collected the variables of OTHER processes.
void vhdl_outer_vars_written(const UHDM::any* body, std::set<std::string>& out) {
    std::set<const UHDM::any*> open;
    vhdl_outer_vars_written_rec(body, out, open, 0);
}

// The outer variables (see above) assigned by the bodies of the VHDL
// functions CALLED in expression `e`: an assignment whose RHS is
// `step(d)` writes them as surely as its own LHS.
void vhdl_calls_outer_vars_written(const UHDM::any* e, std::set<std::string>& out) {
    struct Finder : public UHDM::UhdmListener {
        std::set<std::string>& out;
        explicit Finder(std::set<std::string>& o) : out(o) {}
        void enterFunc_call(const UHDM::func_call* const fc) override {
            auto f = fc->Function();
            if (f && f->Stmt() && is_vhdl_source(f)) vhdl_outer_vars_written(f->Stmt(), out);
        }
        // `t.m(...)` on a protected-type variable writes `t.<member>`.
        void enterMethod_func_call(const UHDM::method_func_call* const mc) override {
            std::string obj;
            if (!vhdl_protected_method_object(mc, obj)) return;
            std::set<std::string> members;
            vhdl_outer_vars_written(mc->Function()->Stmt(), members);
            for (auto& m : members) out.insert(obj + "." + m);
        }
    };
    Finder f(out);
    f.listenAny(e);
}

// Generate a process block for a function call
RTLIL::Process* UhdmImporter::generate_function_process(const function* func_def, const std::string& func_name,
                                                        const std::vector<RTLIL::SigSpec>& args, RTLIL::Wire* result_wire,
                                                        const func_call* fc) {
    // The function's own localparams, as the other two inlining paths bind
    // them.  A local declared over one (`logic [UP_DOWN_VALUE_WIDTH-1:0] v;`)
    // is measured through a typespec that read_uhdm's elaborator SHARES
    // rather than clones per instance, and a shared typespec has no parent
    // chain back to this function -- so the binding has to come from here.
    FuncParamBind fpb_bind_(this, func_def);
    // Unconstrained-formal ranges are per call; a nested call must not leak
    // its own into this one's body, nor this one's out of it.
    struct FormalRangeScope {
        std::map<const UHDM::any*, std::pair<int, int>>& ref;
        std::map<const UHDM::any*, std::pair<int, int>> saved;
        explicit FormalRangeScope(std::map<const UHDM::any*, std::pair<int, int>>& r) : ref(r), saved(r) {}
        ~FormalRangeScope() { ref = saved; }
    } formal_range_scope_(unconstrained_formal_range_);
    // Create a unique process for this function call
    // Using incr_autoidx() for all temp wire numbering instead of local counter
    
    // Generate process name
    std::string proc_name;
    
    // Extract source location information
    std::string src_attr = fc ? get_src_attribute(fc) : get_src_attribute(func_def);
    std::string filename;
    int call_line = 1;

    // Parse the source attribute to extract filename and line number
    if (!src_attr.empty()) {
        size_t colon_pos = src_attr.find(':');
        if (colon_pos != std::string::npos) {
            filename = src_attr.substr(0, colon_pos);
            size_t dot_pos = src_attr.find('.', colon_pos);
            if (dot_pos != std::string::npos) {
                std::string line_str = src_attr.substr(colon_pos + 1, dot_pos - colon_pos - 1);
                call_line = std::stoi(line_str);
            }
        }
    }

    // Create temporary wires for function call context
    // Use Yosys global autoidx counter to match Verilog frontend naming
    // The Verilog frontend creates two contexts: one for the external result and one for internal wires
    std::string func_result_id = stringf("%s$func$%s:%d$%d", func_name.c_str(), filename.c_str(), call_line, incr_autoidx());
    std::string func_call_id = stringf("%s$func$%s:%d$%d", func_name.c_str(), filename.c_str(), call_line, incr_autoidx());

    // Use the call site line number for the process name (matching Verilog frontend)
    proc_name = stringf("$proc$%s:%d$%d", filename.c_str(), call_line, incr_autoidx());
    RTLIL::Process* proc = module->addProcess(RTLIL::escape_id(proc_name));
    
    // Add source attribute from function call location
    if (fc) {
        add_src_attribute(proc->attributes, fc);
    }
    
    // Create the root case for the process  
    proc->root_case = RTLIL::CaseRule();
    RTLIL::CaseRule* root_case = &proc->root_case;
    
    // Add placeholder empty assignments (the Verilog frontend does this for some reason)
    for (int i = 0; i < 5; i++) {
        root_case->actions.push_back(RTLIL::SigSig(RTLIL::SigSpec(), RTLIL::SigSpec()));
    }
    
    // Map function inputs to temporary wires
    std::map<std::string, RTLIL::SigSpec> input_mapping;
    std::vector<RTLIL::Wire*> arg_temp_wires;
    
    // Track local variable widths from function declaration
    std::map<std::string, int> local_var_widths;
    
    if (func_def->Io_decls() && !args.empty()) {
        int arg_idx = 0;
        for (auto io_decl : *func_def->Io_decls()) {
            if (arg_idx < args.size()) {
                std::string io_name = std::string(io_decl->VpiName());
                // Get the actual width from the parameter declaration, not from the argument
                int width = 32; // Default for integer
                
                // Check if this is an integer parameter
                if (io_decl->Typespec()) {
                    const ref_typespec* rts = io_decl->Typespec();
                    if (rts && rts->Actual_typespec()) {
                        const typespec* actual_ts = rts->Actual_typespec();
                        // Integer types are always 32-bit
                        if (actual_ts->UhdmType() == uhdminteger_typespec) {
                            width = 32;
                            if (mode_debug) {
                                uhdm_trace("UHDM: Function parameter %s is integer type, using width=32\n", io_name.c_str());
                            }
                        } else {
                            // For non-integer types, compute width from the formal parameter's typespec
                            int formal_width = get_width_from_typespec(actual_ts, current_instance);
                            // A VHDL UNCONSTRAINED vector formal (`v :
                            // std_logic_vector`, a vector type with no range)
                            // takes its width AND index range from the actual
                            // (#2023).  Measured from its rangeless type it was
                            // one bit, and `for i in v'range` could not unroll.
                            const auto* ult = dynamic_cast<const logic_typespec*>(actual_ts);
                            bool unconstrained = ult && ult->VpiVector() &&
                                                 (!ult->Ranges() || ult->Ranges()->empty()) &&
                                                 !ult->Elem_typespec() && is_vhdl_source(func_def);
                            if (unconstrained && args[arg_idx].size() > 0) {
                                width = args[arg_idx].size();
                                int l = width - 1, r = 0;
                                const any* act = (fc && fc->Tf_call_args() && arg_idx < (int)fc->Tf_call_args()->size())
                                                     ? (*fc->Tf_call_args())[arg_idx] : nullptr;
                                int al, ar;
                                if (act && attribute_prefix_range(act, al, ar) && std::abs(al - ar) + 1 == width) {
                                    l = al;
                                    r = ar;
                                }
                                unconstrained_formal_range_[io_decl] = {l, r};
                            } else if (formal_width > 0) {
                                width = formal_width;
                            } else {
                                width = args[arg_idx].size();
                            }
                            if (mode_debug) {
                                uhdm_trace("UHDM: Function parameter %s is not integer (type=%d), using formal width=%d\n",
                                    io_name.c_str(), actual_ts->UhdmType(), width);
                            }
                        }
                    } else {
                        // No actual typespec
                        width = args[arg_idx].size();
                        if (mode_debug) {
                            uhdm_trace("UHDM: Function parameter %s has no actual typespec, using arg width=%d\n", 
                                io_name.c_str(), width);
                        }
                    }
                } else {
                    // Fallback to argument width if no typespec
                    width = args[arg_idx].size();
                    if (mode_debug) {
                        uhdm_trace("UHDM: Function parameter %s has no typespec, using arg width=%d\n", 
                            io_name.c_str(), width);
                    }
                }
                
                int direction = io_decl->VpiDirection();
                if (direction == vpiRef) direction = vpiInout;   // a ref formal is copy-in / copy-out

                // UNPACKED-array formal (`logic [7:0] mat_a [8]`): the typespec
                // width is the ELEMENT width; the unpacked dims live on the
                // io_decl's Ranges().  Size the staged wire to the whole array
                // (elem0@LSB) and remember the geometry for `mat_a[j][i]` reads.
                int unp_elem_w = 0, unp_low = 0;
                if (io_decl->Ranges() && !io_decl->Ranges()->empty()) {
                    long long n = 1; bool ok = true; bool first = true;
                    for (auto rg : *io_decl->Ranges()) {
                        RTLIL::SigSpec l = import_expression(rg->Left_expr());
                        RTLIL::SigSpec r = import_expression(rg->Right_expr());
                        if (!l.is_fully_const() || !r.is_fully_const()) { ok = false; break; }
                        int li = l.as_const().as_int(), ri = r.as_const().as_int();
                        n *= (std::abs(li - ri) + 1);
                        if (first) { unp_low = std::min(li, ri); first = false; }
                    }
                    if (ok && n > 1 && width > 0) {
                        unp_elem_w = width;
                        width = (int)(width * n);
                    }
                }

                if (direction == vpiInput) {
                    // Input parameter - create temp wire and copy input value
                    std::string temp_name = stringf("$0\\%s.%s$%d",
                        func_call_id.c_str(), io_name.c_str(), incr_autoidx());
                    RTLIL::Wire* temp_wire = module->addWire(RTLIL::escape_id(temp_name), width);
                    if (unp_elem_w > 0) {
                        temp_wire->attributes[uid(RTLIL::escape_id("unpacked_elem_width"))] =
                            RTLIL::Const(unp_elem_w, 32);
                        temp_wire->attributes[uid(RTLIL::escape_id("unpacked_outer_low"))] =
                            RTLIL::Const(unp_low, 32);
                    }

                    // Add source attribute to temp wire
                    if (fc) {
                        add_src_attribute(temp_wire->attributes, fc);
                    }

                    arg_temp_wires.push_back(temp_wire);

                    // Add assignment from actual argument to temp wire.
                    // Sign-extend if the argument wire is signed, zero-extend otherwise.
                    RTLIL::SigSpec arg_val = args[arg_idx];
                    // A '{...}-folded PARAMETER table passed as the unpacked
                    // actual keeps its FIRST entry at the MSBs when the table's
                    // outer range is ascending (`localparam logic [7:0] A2X [8]`,
                    // aes_sbox_canright_pkg) — reverse the elements onto the
                    // elem0@LSB layout the formal uses.
                    if (unp_elem_w > 0 && arg_val.size() == width && fc &&
                        fc->Tf_call_args() && arg_idx < (int)fc->Tf_call_args()->size()) {
                        const any* ae = (*fc->Tf_call_args())[arg_idx];
                        const parameter* ap = nullptr;
                        if (ae && ae->VpiType() == vpiRefObj)
                            if (auto ag = any_cast<const ref_obj*>(ae)->Actual_group())
                                if (ag->UhdmType() == uhdmparameter)
                                    ap = any_cast<const parameter*>(ag);
                        bool tbl_asc = false;
                        if (ap && ap->Typespec() && ap->Typespec()->Actual_typespec())
                            if (auto ats = dynamic_cast<const array_typespec*>(
                                    ap->Typespec()->Actual_typespec()))
                                if (ats->Ranges() && !ats->Ranges()->empty()) {
                                    auto rg = (*ats->Ranges())[0];
                                    RTLIL::SigSpec l = import_expression(rg->Left_expr());
                                    RTLIL::SigSpec r = import_expression(rg->Right_expr());
                                    if (l.is_fully_const() && r.is_fully_const())
                                        tbl_asc = l.as_const().as_int() < r.as_const().as_int();
                                }
                        if (ap && tbl_asc && arg_val.is_fully_const()) {
                            int n = width / unp_elem_w;
                            RTLIL::SigSpec rev;
                            for (int k = n - 1; k >= 0; k--)
                                rev.append(arg_val.extract(k * unp_elem_w, unp_elem_w));
                            arg_val = rev;
                        }
                    }
                    if (arg_val.size() < width) {
                        // Signed only when the actual IS a whole signed wire.
                        // A slice of one is a bit-/part-select or a packed
                        // array element, which is unsigned (LRM 11.8.1,
                        // 7.4.1): `f(a[1])` over `input signed [1:0][2:0] a`
                        // must zero-extend.  Testing the FIRST CHUNK's wire
                        // sign-extended it (slang#1154's popcount read 0).
                        bool is_signed_arg = arg_val.is_wire() && arg_val.as_wire()->is_signed;
                        arg_val.extend_u0(width, is_signed_arg);
                    } else if (arg_val.size() > width) {
                        arg_val = arg_val.extract(0, width);
                    }
                    root_case->actions.push_back(RTLIL::SigSig(temp_wire, arg_val));

                    // Map input parameter to temp wire for use in function body
                    input_mapping[io_name] = temp_wire;
                    // A CONSTANT argument the body never writes is that
                    // constant inside the body.  Mapped to the temp wire, the
                    // guard of a recursive function never folded: `if (exp >
                    // 0) pow = base * pow(base, exp - 1)` inlined both arms at
                    // every level down to the depth limit, twice per level --
                    // 2^21 inlinings, and read_uhdm never finished (sv-elab
                    // regress.sv r20).  With the constant the guard folds and
                    // the recursion stops where the source says.
                    if (arg_val.is_fully_const() && func_def->Stmt() &&
                        !function_body_writes_to(func_def->Stmt(), io_name))
                        input_mapping[io_name] = arg_val;
                } else if (direction == vpiOutput) {
                    // Output parameter - map directly to the output wire
                    // Assignments to this parameter in the function body will
                    // directly update the output wire
                    input_mapping[io_name] = args[arg_idx];
                    if (mode_debug) {
                        uhdm_trace("UHDM: Mapping output parameter %s to wire with width %d\n",
                            io_name.c_str(), width);
                    }
                } else if (direction == vpiInout) {
                    // Inout parameter - needs both input and output handling
                    // For now, treat like output
                    input_mapping[io_name] = args[arg_idx];
                }
                
                arg_idx++;
            }
        }
    }

    // A VHDL ALIAS of a formal (`alias av : std_logic_vector(v'length - 1
    // downto 0) is v;`) arrives as a function-local parameter whose
    // param_assign RHS names the io_decl.  It is the formal's bits under the
    // alias's own index range (GhdlSynth loop01: `av(i)` over
    // `av'reverse_range`).  Without it the name resolved to nothing and the
    // read failed -- or, before the formal took its actual's width, silently
    // read garbage.
    if (is_vhdl_source(func_def) && func_def->Param_assigns()) {
        for (auto pa : *func_def->Param_assigns()) {
            auto alias = dynamic_cast<const parameter*>(pa->Lhs());
            auto rhs = dynamic_cast<const ref_obj*>(pa->Rhs());
            if (!alias || !rhs || !rhs->Actual_group()) continue;
            auto formal = dynamic_cast<const io_decl*>(rhs->Actual_group());
            if (!formal) continue;
            std::string fname(formal->VpiName()), aname(alias->VpiName());
            auto fit = input_mapping.find(fname);
            if (aname.empty() || fit == input_mapping.end()) continue;
            const RTLIL::SigSpec fsig = fit->second;
            const int n = fsig.size();
            int l = n - 1, r = 0;
            if (auto fr = unconstrained_formal_range_.find(formal); fr != unconstrained_formal_range_.end()) {
                l = fr->second.first;
                r = fr->second.second;
            }
            // The alias's own subtype range, when it declares one that folds.
            const VectorOfrange* rs = nullptr;
            if (alias->Typespec() && alias->Typespec()->Actual_typespec()) {
                const typespec* ts = alias->Typespec()->Actual_typespec();
                if (auto lt = dynamic_cast<const logic_typespec*>(ts)) rs = lt->Ranges();
                else if (auto bt = dynamic_cast<const bit_typespec*>(ts)) rs = bt->Ranges();
            }
            if (rs && rs->size() == 1) {
                const range* r0 = (*rs)[0];
                RTLIL::SigSpec ls = r0->Left_expr() ? import_expression(r0->Left_expr(), &input_mapping) : RTLIL::SigSpec();
                RTLIL::SigSpec rr = r0->Right_expr() ? import_expression(r0->Right_expr(), &input_mapping) : RTLIL::SigSpec();
                if (ls.size() > 0 && rr.size() > 0 && ls.is_fully_const() && rr.is_fully_const()) {
                    int al = ls.as_const().as_int(true), ar = rr.as_const().as_int(true);
                    if (std::abs(al - ar) + 1 != n) continue;   // not a plain renaming
                    l = al;
                    r = ar;
                }
            }
            input_mapping[aname] = fsig;
            unconstrained_formal_range_[alias] = {l, r};
            if (mode_debug)
                uhdm_trace("UHDM: VHDL alias %s of formal %s, range (%d, %d)\n", aname.c_str(), fname.c_str(), l, r);
        }
    }

    // Create temporary result wires with proper naming using autoidx
    std::string temp_result2_name = stringf("$0\\%s.$result$%d", 
        func_call_id.c_str(), incr_autoidx());
    std::string temp_result1_name = stringf("$1\\%s.$result$%d", 
        func_call_id.c_str(), incr_autoidx());
    
    RTLIL::Wire* temp_result2_wire = module->addWire(RTLIL::escape_id(temp_result2_name), result_wire->width);
    RTLIL::Wire* temp_result1_wire = module->addWire(RTLIL::escape_id(temp_result1_name), result_wire->width);
    
    // Add source attributes to these wires
    if (fc) {
        add_src_attribute(temp_result2_wire->attributes, fc);
        add_src_attribute(temp_result1_wire->attributes, fc);
    }
    
    // Add assignment chaining for results
    root_case->actions.push_back(RTLIL::SigSig(temp_result2_wire, temp_result1_wire));
    
    std::string temp_result_final_name = stringf("$0\\%s.$result$%d",
        func_result_id.c_str(), incr_autoidx());
    RTLIL::Wire* temp_result_final_wire = module->addWire(RTLIL::escape_id(temp_result_final_name), result_wire->width);
    
    // Add source attribute to final result wire
    if (fc) {
        add_src_attribute(temp_result_final_wire->attributes, fc);
    }
    
    root_case->actions.push_back(RTLIL::SigSig(temp_result_final_wire, temp_result1_wire));
    
    // Create the main function result wire (using func_result_id for proper source location)
    std::string result_var = stringf("%s.$result", func_result_id.c_str());
    RTLIL::Wire* func_result_wire = module->wire(RTLIL::escape_id(result_var));
    if (!func_result_wire) {
        func_result_wire = module->addWire(RTLIL::escape_id(result_var), result_wire->width);
    }
    
    // Prescan the function to identify which variables are used as return values
    std::set<std::string> return_vars;
    scan_for_return_variables(func_def->Stmt(), func_name, return_vars, func_def);
    
    // Check if the function actually assigns to its return value
    bool has_return_assignment = false;
    scan_for_direct_return_assignment(func_def->Stmt(), func_name, has_return_assignment);
    
    // If function doesn't assign to its return value, initialize result to 0
    // This prevents proc_init errors when called from initial blocks
    if (!has_return_assignment) {
        uhdm_trace("UHDM: Function %s doesn't assign to its return value, initializing to 0\n", func_name.c_str());
        root_case->actions.push_back(RTLIL::SigSig(temp_result1_wire, RTLIL::SigSpec(0, result_wire->width)));
    }
    
    // Always add the function name itself as a return variable
    // This handles direct assignments like fsm_function = IDLE
    input_mapping[func_name] = temp_result1_wire;
    uhdm_trace("UHDM: Mapping function name '%s' to result wire\n", func_name.c_str());
    
    // Also add any actual local variables that are assigned to the function name
    // The prescanning found these intermediate variables
    // We already filtered out input parameters in scan_for_return_variables
    for (const auto& var : return_vars) {
        // A local ACCUMULATED into (`result = result | x;`) must keep its OWN
        // wire: the alias binds it to the single result staging wire, so each
        // statement writes that wire and its own cell reads it back -- a
        // combinational loop once the clocked context suppresses the
        // current_comb_values threading that hides it in a comb call site.
        // Left aliased, NVDLA's Catapult-generated MUX1HOT_* helpers closed
        // 120 logic loops in NV_NVDLA_SDP_CORE_Y_cvt_core alone.  Without the
        // alias the ordinary SSA renaming in process_stmt_to_case applies and
        // the body's explicit `<func> = <local>` return assignment copies the
        // final value onto the result chain.
        if (func_def->Stmt() &&
            stmt_self_accumulates_name(func_def->Stmt(), var)) {
            uhdm_trace("UHDM: Return variable '%s' of %s is self-accumulated — "
                       "keeping its own wire instead of aliasing the result\n",
                       var.c_str(), func_name.c_str());
            continue;
        }
        input_mapping[var] = temp_result1_wire;
        uhdm_trace("UHDM: Mapping return variable '%s' to result wire for function %s\n",
            var.c_str(), func_name.c_str());
    }
    
    // Process the function body into switches
    int func_temp_counter = 0; // Not used anymore, kept for compatibility
    uhdm_trace("UHDM: Processing function body for %s\n", func_name.c_str());
    if (func_def->Stmt()) {
        uhdm_trace("UHDM: Function has statement of type %d\n", func_def->Stmt()->VpiType());
    } else {
        uhdm_trace("UHDM: Function has no statement body!\n");
    }
    
    // Expose the return struct typespec so process_stmt_to_case can map
    // `funcname.field = ...` (hier_path LHS) writes to the right result slice
    // (a struct-returning function like rp32's dec32 otherwise stays 0).
    const UHDM::struct_typespec* saved_ret_struct = current_func_return_struct_ts;
    current_func_return_struct_ts = nullptr;
    if (func_def->Return() && func_def->Return()->Typespec() &&
        func_def->Return()->Typespec()->Actual_typespec() &&
        func_def->Return()->Typespec()->Actual_typespec()->UhdmType() == uhdmstruct_typespec) {
        current_func_return_struct_ts = any_cast<const UHDM::struct_typespec*>(
            func_def->Return()->Typespec()->Actual_typespec());
    }
    // Measured AFTER the formals: a VHDL local sized by an unconstrained
    // formal's range (`variable ret : std_logic_vector(reg'range)`) needs
    // the actual's range in unconstrained_formal_range_ (#2030).  Measured
    // first, `reg'left` did not fold and `ret` was one bit.
    // Process local variables from function definition
    if (func_def->Variables()) {
        for (auto var : *func_def->Variables()) {
            std::string var_name = std::string(var->VpiName());
            int var_width = 1; // Default width
            
            // Check for integer variables (always 32-bit in Verilog)
            if (var->UhdmType() == uhdminteger_var) {
                var_width = 32;  // Integer variables are always 32-bit signed
            }
            // Try to get the actual width from the variable's typespec
            else if (var->UhdmType() == uhdmlogic_var) {
                const logic_var* lv = any_cast<const logic_var*>(var);
                if (lv && lv->Typespec()) {
                    const ref_typespec* rts = lv->Typespec();
                    if (rts && rts->Actual_typespec()) {
                        const typespec* actual_ts = rts->Actual_typespec();
                        // Check if it's a logic typespec with ranges
                        if (actual_ts->UhdmType() == uhdmlogic_typespec) {
                            const logic_typespec* lts = any_cast<const logic_typespec*>(actual_ts);
                            if (lts && lts->Ranges()) {
                                for (auto range : *lts->Ranges()) {
                                    // Need to evaluate range expressions with parameters available
                                    // Pass nullptr for input_mapping to use module parameters
                                    RTLIL::SigSpec left_sig = import_expression(any_cast<const expr*>(range->Left_expr()), nullptr);
                                    RTLIL::SigSpec right_sig = import_expression(any_cast<const expr*>(range->Right_expr()), nullptr);
                                    if (left_sig.is_fully_const() && right_sig.is_fully_const()) {
                                        int left_val = left_sig.as_int();
                                        int right_val = right_sig.as_int();
                                        var_width = std::abs(left_val - right_val) + 1;
                                        // A VHDL local's index range, for its
                                        // element selects: `variable ret :
                                        // std_logic_vector(inp'reverse_range)`
                                        // is ASCENDING, ret(i) at bit right - i
                                        // (#2030).
                                        if (lts->Ranges()->size() == 1 && is_vhdl_source(func_def))
                                            unconstrained_formal_range_[var] = {left_val, right_val};
                                        break;
                                    }
                                }
                            }
                        }
                    }
                }
            }
            
            // A STRUCT / enum / packed-array-typed local (var->UhdmType() is
            // struct_var / enum_var / packed_array_var, none handled above)
            // fell through to the default width 1, so every field write and the
            // struct return collapsed to a single bit -> 0.  tlul's
            // extract_d2h_rsp_intg returns a `tl_d2h_rsp_intg_t` struct built
            // field-by-field; a 1-bit `payload` dropped opcode/size/error and
            // the whole D-channel integrity ECC computed over garbage.  Recover
            // the real width from the typespec.
            if (var_width <= 1) {
                int gw = get_width(var, current_instance);
                if (gw > var_width) var_width = gw;
            }
            // A VHDL `variable s : string(1 to 4) := "0123";` arrives with a
            // bare string typespec (the constraint is not kept): its
            // initializer is the only measure of it (#2030).
            if (var_width <= 1 && is_vhdl_source(func_def))
                if (auto v = dynamic_cast<const variables*>(var))
                    if (auto c = dynamic_cast<const constant*>(v->Expr()))
                        if (c->VpiConstType() == vpiStringConst && c->VpiSize() > var_width)
                            var_width = c->VpiSize();
            local_var_widths[var_name] = var_width;
            if (mode_debug) {
                uhdm_trace("UHDM: Function %s local variable %s width=%d\n", 
                    func_name.c_str(), var_name.c_str(), var_width);
            }
        }
    }

    // Early-`return` guard: a taken return must kill every later statement
    // (later unrolled loop iterations included) — otherwise a priority
    // encoder like CVA6 miss_handler's get_victim_cl OR'd every match and a
    // bare `if (m[i]) return i;` loop returned the LAST match.  The 1-bit
    // ret_taken wire starts 0; return sets it; process_stmt_to_case chains
    // everything after a possibly-taken return behind `switch (ret_taken)
    // case 0`.
    // The flag is a pure SSA VALUE in input_mapping (NOT a wire): RTLIL
    // switch signals do not see in-process assignments, but this route
    // phi-merges input_mapping through if/else, so the value is correct at
    // every point and the chained guard switches read the mux network.
    bool have_ret_guard = stmt_contains_return(func_def->Stmt());
    if (have_ret_guard)
        input_mapping["$__ret_taken$"] = RTLIL::SigSpec(RTLIL::State::S0, 1);
    // Static state (LRM 6.21): `static int slot = 5;` in an automatic
    // function keeps its value across calls.  Back it with one module
    // register `\<fn>.<var>`; the body reads its current value and the
    // calling always_ff clocks the body's final value into it.
    std::vector<std::pair<RTLIL::Wire*, std::string>> static_regs;
    for (auto sv : function_static_state_vars(func_def)) {
        std::string vn(sv->VpiName());
        std::string rn = "\\" + func_name + "." + vn;
        RTLIL::Wire* reg = module->wire(rn);
        if (!reg) {
            int w = local_var_widths.count(vn) ? local_var_widths[vn] : get_width(sv, current_instance);
            reg = module->addWire(rn, w > 0 ? w : 32);
            add_src_attribute(reg->attributes, sv);
            RTLIL::Const init(0, reg->width);   // static int: 0 (LRM 6.8)
            // The initialiser is on the variable, or (Surelog) a declaration
            // assignment `slot = 5` at the head of the body whose LHS is the
            // variable object itself.
            const any* init_expr = sv->Expr();
            std::function<void(const any*)> find_init = [&](const any* st) {
                if (!st || init_expr) return;
                if (st->UhdmType() == uhdmassignment) {
                    auto as = any_cast<const assignment*>(st);
                    if (as->Lhs() && dynamic_cast<const UHDM::variables*>(as->Lhs()) &&
                        as->Lhs()->VpiName() == vn)
                        init_expr = as->Rhs();
                } else if (st->UhdmType() == uhdmbegin) {
                    auto b = any_cast<const begin*>(st);
                    if (b->Stmts()) for (auto x : *b->Stmts()) find_init(x);
                } else if (st->UhdmType() == uhdmnamed_begin) {
                    auto b = any_cast<const named_begin*>(st);
                    if (b->Stmts()) for (auto x : *b->Stmts()) find_init(x);
                }
            };
            find_init(func_def->Stmt());
            if (init_expr) {
                RTLIL::SigSpec iv = import_expression(any_cast<const expr*>(init_expr));
                if (iv.is_fully_const()) { init = iv.as_const(); init.resize(reg->width, RTLIL::State::S0); }
            }
            reg->attributes[ID::init] = init;
        }
        auto inf = static_state_inflight_.find(reg);
        input_mapping[vn] = inf != static_state_inflight_.end() ? inf->second : RTLIL::SigSpec(reg);
        static_regs.push_back({reg, vn});
    }
    // An AUTOMATIC local with an initializer (`variable p : std_logic :=
    // '0'`, every VHDL function variable) starts each call at that value.
    // Without it the first read of the local found no value ("Reference to
    // unknown signal: p", #2023) and the result was undriven.
    if (func_def->Variables())
        for (auto v : *func_def->Variables()) {
            std::string vn(v->VpiName());
            if (vn.empty() || input_mapping.count(vn) || !v->Expr()) continue;
            if (std::any_of(static_regs.begin(), static_regs.end(),
                            [&](const auto& sr) { return sr.second == vn; }))
                continue;
            RTLIL::SigSpec iv = import_expression(any_cast<const expr*>(v->Expr()), &input_mapping);
            if (iv.empty()) continue;
            int w = local_var_widths.count(vn) ? local_var_widths[vn] : iv.size();
            if (w > 0 && iv.size() != w) iv.extend_u0(w);
            // A temp wire, as every assignment to a local gets: the loop
            // accumulator logic treats the mapping as the local's target.
            RTLIL::Wire* tw = module->addWire(
                RTLIL::escape_id(stringf("$0\\%s.%s$%d", func_call_id.c_str(), vn.c_str(), incr_autoidx())),
                iv.size());
            if (fc) add_src_attribute(tw->attributes, fc);
            root_case->actions.push_back(RTLIL::SigSig(tw, iv));
            input_mapping[vn] = RTLIL::SigSpec(tw);
        }
    // An IMPURE VHDL function declared in a process may assign the
    // process's VARIABLES (`s := s xor a; return s;`): each such variable is
    // an implicit inout of the call.  It enters with the caller's in-flight
    // value and its final value is written back into the caller's active arm
    // below.  Without this the write went to a fresh function-local and the
    // variable never changed.
    std::vector<std::pair<RTLIL::Wire*, std::string>> outer_writes;
    // The write-back needs the caller's process (the comb-style body every
    // clocked VHDL process without an asynchronous reset takes).  Elsewhere
    // -- the async-reset sync path -- the writes would be dropped silently,
    // so refuse.
    if (!current_comb_process && is_vhdl_source(func_def) && func_def->Stmt()) {
        std::set<std::string> ow;
        vhdl_outer_vars_written(func_def->Stmt(), ow);
        if (!ow.empty() || !vhdl_method_seed_members_.empty())
            log_error("%s: VHDL subprogram '%s' assigns state outside itself (%s) in a process "
                      "the reader cannot thread it through yet (an asynchronous reset) (#2044)\n",
                      get_src_attribute(fc ? (const any*)fc : func_def).c_str(), func_name.c_str(),
                      ow.empty() ? "a protected type's state" : ow.begin()->c_str());
    }
    if (current_comb_process && is_vhdl_source(func_def) && func_def->Stmt()) {
        std::set<std::string> names, seeds;
        vhdl_outer_vars_written(func_def->Stmt(), names);
        seeds = names;
        for (auto& m : vhdl_method_seed_members_) seeds.insert(m);
        vhdl_method_seed_members_.clear();   // this call's, not a nested call's
        for (auto& vn : seeds) {
            if (input_mapping.count(vn) || local_var_widths.count(vn)) continue;
            RTLIL::Wire* w = name_map.count(vn) ? name_map[vn] : module->wire(RTLIL::escape_id(vn));
            if (!w) continue;
            // The in-flight value is kept under the WIRE's name (a protected
            // member `crcreg` is the wire `t.crcreg`).
            std::string wn = w->name.str();
            if (!wn.empty() && wn[0] == '\\') wn = wn.substr(1);
            RTLIL::SigSpec cur(w);
            if (auto rm = comb_read_map()) {
                auto it = rm->find(wn);
                if (it == rm->end()) it = rm->find(vn);
                if (it != rm->end() && it->second.size() == w->width) cur = it->second;
            }
            RTLIL::Wire* tw = module->addWire(
                RTLIL::escape_id(stringf("$0\\%s.%s$%d", func_call_id.c_str(), vn.c_str(), incr_autoidx())),
                w->width);
            if (fc) add_src_attribute(tw->attributes, fc);
            root_case->actions.push_back(RTLIL::SigSig(tw, cur));
            input_mapping[vn] = RTLIL::SigSpec(tw);
            if (names.count(vn)) outer_writes.push_back({w, vn});
        }
    }
    auto saved_static_vars = active_static_vars_;
    for (auto& [reg, vn] : static_regs) active_static_vars_.insert(vn);
    process_stmt_to_case(func_def->Stmt(), root_case, temp_result1_wire, input_mapping, func_name, func_temp_counter, func_call_id, local_var_widths);
    active_static_vars_ = saved_static_vars;
    for (auto& [w, vn] : outer_writes) {
        RTLIL::SigSpec val = input_mapping.count(vn) ? input_mapping[vn] : RTLIL::SigSpec();
        if (val.size() != w->width) continue;
        RTLIL::CaseRule* target = active_comb_case_ ? active_comb_case_ : &current_comb_process->root_case;
        RTLIL::SigSpec tgt = map_to_temp_wire(RTLIL::SigSpec(w));
        // Later wins: a case's actions run BEFORE its switches, so an
        // earlier write in an arm (`if sof then ok := t.clear; end if;`)
        // would otherwise override this one (`o <= t.add(d)`).
        remove_target_from_switches(target, tgt);
        target->actions.push_back(RTLIL::SigSig(tgt, val));
        if (in_always_ff_body_mode) {
            record_ff_blocking_write(RTLIL::SigSpec(w), val);
        } else {
            std::string sn = w->name.str();
            if (!sn.empty() && sn[0] == '\\') sn = sn.substr(1);
            current_comb_values[sn] = val;
        }
        uhdm_trace("UHDM: impure function %s writes back outer variable %s\n", func_name.c_str(), vn.c_str());
    }
    if (have_ret_guard) input_mapping.erase("$__ret_taken$");
    for (auto& [reg, vn] : static_regs) {
        RTLIL::SigSpec next = input_mapping.count(vn) ? input_mapping[vn] : RTLIL::SigSpec(reg);
        bool unconditional = true;
        for (const any* p = fc ? fc->VpiParent() : nullptr; p; p = p->VpiParent()) {
            int t = p->UhdmType();
            if (t == uhdmalways || t == uhdminitial || t == uhdmfinal_stmt) break;
            if (t == uhdmif_stmt || t == uhdmif_else || t == uhdmcase_stmt || t == uhdmcase_item ||
                t == uhdmfor_stmt || t == uhdmwhile_stmt || t == uhdmrepeat || t == uhdmforeach_stmt ||
                t == uhdmdo_while || t == uhdmforever_stmt ||
                (t == uhdmoperation && any_cast<const operation*>(p)->VpiOpType() == vpiConditionOp)) {
                unconditional = false;
                break;
            }
        }
        bool clocked = (in_always_ff_body_mode || in_always_ff_context) && !current_ff_clock_sig.empty();
        if (!clocked || !unconditional) {
            log_warning("%s: static variable '%s' of function '%s' keeps state across calls; "
                        "only an unconditional call from an always_ff is supported -- it is read "
                        "as its initial value here\n", get_src_attribute(fc ? (const any*)fc : func_def).c_str(),
                        vn.c_str(), func_name.c_str());
            continue;
        }
        static_state_inflight_[reg] = next;
        bool pos = current_ff_edges.empty() ? true : current_ff_edges.front().second;
        bool driven = false;
        for (auto c : module->cells())
            if (c->type == ID($dff) && c->hasPort(ID::Q) && c->getPort(ID::Q) == RTLIL::SigSpec(reg))
                { c->setPort(ID::D, next); driven = true; }
        if (!driven) {
            RTLIL::Cell* ff = module->addDff(NEW_ID, current_ff_clock_sig, next, reg, pos);
            if (fc) add_src_attribute(ff->attributes, fc);
        }
    }
    current_func_return_struct_ts = saved_ret_struct;

    // Create nosync wires for the function context (these get set to 'x)
    std::string result_wire_name = stringf("\\%s.$result", func_call_id.c_str());
    
    RTLIL::Wire* nosync_result = module->wire(RTLIL::escape_id(result_wire_name));
    if (!nosync_result) {
        nosync_result = module->addWire(RTLIL::escape_id(result_wire_name), result_wire->width);
        nosync_result->attributes[uid(RTLIL::escape_id("\\nosync"))] = RTLIL::Const(1);
        // Add source attribute
        if (fc) {
            add_src_attribute(nosync_result->attributes, fc);
        }
    }
    
    // Create nosync wires for output parameters only (input parameters don't need them)
    std::vector<RTLIL::Wire*> nosync_arg_wires;
    if (func_def->Io_decls()) {
        for (auto io_decl : *func_def->Io_decls()) {
            int direction = io_decl->VpiDirection();
            if (direction == vpiRef) direction = vpiInout;   // a ref formal is copy-in / copy-out
            // Skip input parameters - they don't need nosync wires with X assignments
            if (direction == vpiInput) {
                continue;
            }
            
            std::string io_name = std::string(io_decl->VpiName());
            std::string nosync_name = stringf("\\%s.%s", func_call_id.c_str(), io_name.c_str());
            
            // Determine width from the corresponding argument
            int width = 1;
            int idx = 0;
            for (auto io : *func_def->Io_decls()) {
                if (io == io_decl && idx < args.size()) {
                    width = args[idx].size();
                    break;
                }
                idx++;
            }
            
            RTLIL::Wire* nosync_wire = module->wire(RTLIL::escape_id(nosync_name));
            if (!nosync_wire) {
                nosync_wire = module->addWire(RTLIL::escape_id(nosync_name), width);
                nosync_wire->attributes[uid(RTLIL::escape_id("\\nosync"))] = RTLIL::Const(1);
                // Add source attribute
                if (fc) {
                    add_src_attribute(nosync_wire->attributes, fc);
                }
            }
            nosync_arg_wires.push_back(nosync_wire);
        }
    }
    
    // Create nosync wires for local variables
    std::vector<RTLIL::Wire*> nosync_local_wires;
    for (const auto& [var_name, var_width] : local_var_widths) {
        std::string nosync_name = stringf("\\%s.%s", func_call_id.c_str(), var_name.c_str());
        
        RTLIL::Wire* nosync_wire = module->wire(RTLIL::escape_id(nosync_name));
        if (!nosync_wire) {
            nosync_wire = module->addWire(RTLIL::escape_id(nosync_name), var_width);
            nosync_wire->attributes[uid(RTLIL::escape_id("\\nosync"))] = RTLIL::Const(1);
            // Add source attribute
            if (fc) {
                add_src_attribute(nosync_wire->attributes, fc);
            }
        }
        nosync_local_wires.push_back(nosync_wire);
    }
    
    // Add sync rule to update outputs (matching Verilog frontend exactly)
    RTLIL::SyncRule* sync = new RTLIL::SyncRule;
    sync->type = RTLIL::STa;  // Always
    
    // Main result assignment - only update the function result wire directly from temp result
    sync->actions.push_back(RTLIL::SigSig(func_result_wire, temp_result_final_wire));
    
    // Set nosync wires to 'x (matching Verilog frontend order exactly)
    sync->actions.push_back(RTLIL::SigSig(nosync_result, RTLIL::SigSpec(RTLIL::State::Sx, nosync_result->width)));
    // All argument nosync wires (including state)
    for (auto nosync_wire : nosync_arg_wires) {
        sync->actions.push_back(RTLIL::SigSig(nosync_wire, RTLIL::SigSpec(RTLIL::State::Sx, nosync_wire->width)));
    }
    // All local variable nosync wires
    for (auto nosync_wire : nosync_local_wires) {
        sync->actions.push_back(RTLIL::SigSig(nosync_wire, RTLIL::SigSpec(RTLIL::State::Sx, nosync_wire->width)));
    }
    
    proc->syncs.push_back(sync);
    
    // Connect the internal function result wire to the external result wire
    module->connect(result_wire, func_result_wire);
    
    return proc;
}


// Helper function to check if a function directly assigns to its return value
void UhdmImporter::scan_for_direct_return_assignment(const any* stmt, const std::string& func_name, 
                                                     bool& found) {
    if (!stmt || found) return;
    
    int type = stmt->UhdmType();
    switch(type) {
    case uhdmassignment: {
        const assignment* assign = any_cast<const assignment*>(stmt);
        if (assign && assign->Lhs()) {
            if (assign->Lhs()->UhdmType() == uhdmref_obj) {
                const ref_obj* lhs_ref = any_cast<const ref_obj*>(assign->Lhs());
                if (lhs_ref && std::string(lhs_ref->VpiName()) == func_name) {
                    found = true;
                    return;
                }
            }
        }
        break;
    }
    
    case uhdmbegin: {
        const begin* bg = any_cast<const begin*>(stmt);
        if (bg && bg->Stmts()) {
            for (auto s : *bg->Stmts()) {
                scan_for_direct_return_assignment(s, func_name, found);
                if (found) return;
            }
        }
        break;
    }
    
    case uhdmnamed_begin: {
        const named_begin* nbg = any_cast<const named_begin*>(stmt);
        if (nbg && nbg->Stmts()) {
            for (auto s : *nbg->Stmts()) {
                scan_for_direct_return_assignment(s, func_name, found);
                if (found) return;
            }
        }
        break;
    }
    
    case uhdmif_else: {
        const if_else* ie = any_cast<const if_else*>(stmt);
        if (ie) {
            if (ie->VpiStmt()) {
                scan_for_direct_return_assignment(ie->VpiStmt(), func_name, found);
            }
            if (!found && ie->VpiElseStmt()) {
                scan_for_direct_return_assignment(ie->VpiElseStmt(), func_name, found);
            }
        }
        break;
    }
    
    case uhdmcase_stmt: {
        const case_stmt* cs = any_cast<const case_stmt*>(stmt);
        if (cs && cs->Case_items()) {
            for (auto item : *cs->Case_items()) {
                const case_item* ci = any_cast<const case_item*>(item);
                if (ci && ci->Stmt()) {
                    scan_for_direct_return_assignment(ci->Stmt(), func_name, found);
                    if (found) return;
                }
            }
        }
        break;
    }
    
    case uhdmfor_stmt: {
        const for_stmt* fs = any_cast<const for_stmt*>(stmt);
        if (fs && fs->VpiStmt()) {
            scan_for_direct_return_assignment(fs->VpiStmt(), func_name, found);
        }
        break;
    }
    
    default:
        break;
    }
}

// Helper: does any assignment LHS inside `stmt` (recursively) target
// `var_name`?  Counts full-wire writes, bit-selects, part-selects, and
// indexed part-selects.  Used to decide whether a function parameter
// passed by value can be const-folded — if the body mutates it, the
// folded constant would be stale by the time the parameter is re-read.
std::vector<const UHDM::variables*> UhdmImporter::function_static_state_vars(const UHDM::function* f) {
    std::vector<const UHDM::variables*> out;
    if (!f || !f->VpiAutomatic() || !f->Variables() || !f->Stmt()) return out;
    for (auto v : *f->Variables()) {
        // Surelog flags an automatic UNPACKED ARRAY local on its element
        // variable, not on the array_var: `logic [1:0] sc[2];` in an
        // automatic function has no vpiAutomatic of its own, exactly like
        // `static logic [1:0] ks[2];`, and only the element (vpiReg) tells
        // them apart.  Reading the array_var alone backed every array local
        // of every automatic function with a static register (rggen's
        // get_hw_next_value.set_clear), whose 0 init then conflicted with
        // the X-initialised value the body actually computes.
        bool automatic = v->VpiAutomatic();
        if (!automatic && v->UhdmType() == uhdmarray_var) {
            auto av = any_cast<const array_var*>(v);
            if (av->Variables() && !av->Variables()->empty() &&
                av->Variables()->front()->VpiAutomatic())
                automatic = true;
        }
        if (!automatic && function_body_writes_to(f->Stmt(), std::string(v->VpiName())))
            out.push_back(v);
    }
    return out;
}

bool UhdmImporter::function_body_writes_to(const any* stmt, const std::string& var_name) {
    if (!stmt) return false;
    int type = stmt->UhdmType();
    switch (type) {
    case uhdmassignment: {
        const assignment* assign = any_cast<const assignment*>(stmt);
        if (assign && assign->Lhs()) {
            const any* lhs = assign->Lhs();
            std::string lhs_name;
            switch (lhs->UhdmType()) {
            case uhdmref_obj:
                lhs_name = std::string(any_cast<const ref_obj*>(lhs)->VpiName());
                break;
            case uhdmbit_select:
                lhs_name = std::string(any_cast<const bit_select*>(lhs)->VpiName());
                break;
            case uhdmpart_select:
                lhs_name = std::string(any_cast<const part_select*>(lhs)->VpiName());
                break;
            case uhdmindexed_part_select:
                lhs_name = std::string(
                    any_cast<const indexed_part_select*>(lhs)->VpiName());
                break;
            default:
                break;
            }
            if (lhs_name == var_name) return true;
        }
        return false;
    }
    case uhdmoperation: {
        // `v++` / `++v` / `v--` / `--v` as a statement writes v too (a
        // `for` body's `i++; continue;`, sv-elab#157).
        auto op = any_cast<const UHDM::operation*>(stmt);
        int t = op->VpiOpType();
        if ((t == vpiPostIncOp || t == vpiPreIncOp || t == vpiPostDecOp || t == vpiPreDecOp) &&
            op->Operands() && !op->Operands()->empty()) {
            const any* o = (*op->Operands())[0];
            if (!o->VpiName().empty() && std::string(o->VpiName()) == var_name) return true;
        }
        return false;
    }
    case uhdmbegin: {
        const begin* bg = any_cast<const begin*>(stmt);
        if (bg && bg->Stmts())
            for (auto s : *bg->Stmts())
                if (function_body_writes_to(s, var_name)) return true;
        return false;
    }
    case uhdmnamed_begin: {
        const named_begin* nbg = any_cast<const named_begin*>(stmt);
        if (nbg && nbg->Stmts())
            for (auto s : *nbg->Stmts())
                if (function_body_writes_to(s, var_name)) return true;
        return false;
    }
    case uhdmif_stmt: {
        const if_stmt* is = any_cast<const if_stmt*>(stmt);
        return is && is->VpiStmt() && function_body_writes_to(is->VpiStmt(), var_name);
    }
    case uhdmif_else: {
        const if_else* ie = any_cast<const if_else*>(stmt);
        if (!ie) return false;
        if (ie->VpiStmt() && function_body_writes_to(ie->VpiStmt(), var_name))
            return true;
        if (ie->VpiElseStmt() && function_body_writes_to(ie->VpiElseStmt(), var_name))
            return true;
        return false;
    }
    case uhdmcase_stmt: {
        const case_stmt* cs = any_cast<const case_stmt*>(stmt);
        if (cs && cs->Case_items())
            for (auto item : *cs->Case_items()) {
                const case_item* ci = any_cast<const case_item*>(item);
                if (ci && ci->Stmt() && function_body_writes_to(ci->Stmt(), var_name))
                    return true;
            }
        return false;
    }
    case uhdmfor_stmt: {
        const for_stmt* fs = any_cast<const for_stmt*>(stmt);
        return fs && fs->VpiStmt() && function_body_writes_to(fs->VpiStmt(), var_name);
    }
    case uhdmwhile_stmt: {
        const while_stmt* ws = any_cast<const while_stmt*>(stmt);
        return ws && ws->VpiStmt() && function_body_writes_to(ws->VpiStmt(), var_name);
    }
    case uhdmrepeat: {
        const repeat* rs = any_cast<const repeat*>(stmt);
        return rs && rs->VpiStmt() && function_body_writes_to(rs->VpiStmt(), var_name);
    }
    default:
        return false;
    }
}

// Helper function to scan a statement and find variables assigned to the function name
void UhdmImporter::scan_for_return_variables(const any* stmt, const std::string& func_name,
                                              std::set<std::string>& return_vars, const function* func_def) {
    if (!stmt) return;
    
    int type = stmt->UhdmType();
    switch(type) {
    case uhdmassignment: {
        const assignment* assign = any_cast<const assignment*>(stmt);
        if (assign && assign->Lhs() && assign->Rhs()) {
            // Check if LHS is the function name
            if (assign->Lhs()->UhdmType() == uhdmref_obj) {
                const ref_obj* lhs_ref = any_cast<const ref_obj*>(assign->Lhs());
                if (lhs_ref && std::string(lhs_ref->VpiName()) == func_name) {
                    // RHS is being assigned to function name - track what it is
                    // Track intermediate variables that are assigned to the function
                    if (assign->Rhs()->UhdmType() == uhdmref_obj) {
                        const ref_obj* rhs_ref = any_cast<const ref_obj*>(assign->Rhs());
                        if (rhs_ref) {
                            std::string var_name = std::string(rhs_ref->VpiName());
                            // Check if this is a local variable (not an input parameter)
                            // by seeing if it's NOT already in input_mapping
                            // Input parameters would have been mapped already
                            bool is_input_param = false;
                            if (func_def && func_def->Io_decls()) {
                                for (auto io : *func_def->Io_decls()) {
                                    if (std::string(io->VpiName()) == var_name) {
                                        is_input_param = true;
                                        break;
                                    }
                                }
                            }
                            
                            // Also check if this is a parameter (constant) 
                            // Parameters should not be treated as return variables
                            bool is_parameter = false;
                            
                            // Check if the ref_obj has Actual_group pointing to a parameter
                            if (rhs_ref->Actual_group() && rhs_ref->Actual_group()->VpiType() == vpiParameter) {
                                is_parameter = true;
                            }
                            // An ENUM CONSTANT (or any other constant) on the
                            // right of `f = X` is a VALUE, not a local the
                            // body stages the result in.  Aliasing it to the
                            // result wire turned every `pushpop_reg_length =
                            // RA_S0` of cv32e40x_pkg's register-list decoder
                            // into `result = result`: the function's result
                            // had no driver, `decode.registers_saved` read 0
                            // and the push/pop sequencer computed `sreg` from
                            // it (cv32e40x / cv32e40s sequencer, formal
                            // `differs`, co-sim PASS).  The parameter test
                            // above never saw it: the actual is an enum_const.
                            if (rhs_ref->Actual_group()) {
                                auto at = rhs_ref->Actual_group()->UhdmType();
                                if (at == uhdmenum_const || at == uhdmconstant ||
                                    at == uhdmparameter || at == uhdmtype_parameter)
                                    is_parameter = true;
                            }
                            if (!is_parameter) {
                                build_enum_const_map();
                                if (enum_const_values_.count(var_name)) is_parameter = true;
                            }
                            
                            // Also check module parameters
                            RTLIL::IdString param_id = uid(RTLIL::escape_id(var_name));
                            if (module && module->parameter_default_values.count(param_id)) {
                                is_parameter = true;
                            }
                            // `f2 = b;` where b is a MODULE signal (an input,
                            // a net, a module-level variable) is a plain read,
                            // not a result accumulator: a return variable is
                            // one the function DECLARES.  Taking the module
                            // signal as the return variable mapped it onto the
                            // result wire and left the inlined result undriven
                            // (YosysHQ/yosys#3327: `a = f1(); f1 = f2(); f2 =
                            // b;` gave `a` no driver at all).
                            bool is_module_signal = false;
                            if (!is_input_param && !is_parameter && rhs_ref->Actual_group()) {
                                const UHDM::any* act = rhs_ref->Actual_group();
                                bool declared_in_func = false;
                                if (func_def && func_def->Variables())
                                    for (auto fv : *func_def->Variables())
                                        if (fv == act || std::string(fv->VpiName()) == var_name) { declared_in_func = true; break; }
                                if (!declared_in_func && func_def && func_def->Return() &&
                                    std::string(func_def->Return()->VpiName()) == var_name)
                                    declared_in_func = true;
                                if (!declared_in_func) {
                                    int at = act->UhdmType();
                                    if (at == uhdmlogic_net || at == uhdmnet || at == uhdmarray_net ||
                                        at == uhdmpacked_array_net || at == uhdmstruct_net)
                                        is_module_signal = true;
                                    else if (auto pv = act->VpiParent())
                                        if (pv->UhdmType() == uhdmmodule_inst || pv->UhdmType() == uhdminterface_inst ||
                                            pv->UhdmType() == uhdmgen_scope || pv->UhdmType() == uhdmgen_scope_array ||
                                            pv->UhdmType() == uhdmpackage)
                                            is_module_signal = true;
                                }
                            }
                            if (is_module_signal) {
                                if (mode_debug)
                                    uhdm_trace("UHDM: Skipping module signal '%s' in function %s (not a return variable)\n",
                                        var_name.c_str(), func_name.c_str());
                            } else
                            if (!is_input_param && !is_parameter) {
                                return_vars.insert(var_name);
                                if (mode_debug) {
                                    uhdm_trace("UHDM: Found return variable '%s' for function %s\n", 
                                        var_name.c_str(), func_name.c_str());
                                }
                            } else if (is_parameter && mode_debug) {
                                uhdm_trace("UHDM: Skipping parameter '%s' in function %s (not a return variable)\n",
                                    var_name.c_str(), func_name.c_str());
                            }
                        }
                    }
                }
            }
        }
        break;
    }
    
    case uhdmbegin: {
        const begin* bg = any_cast<const begin*>(stmt);
        if (bg && bg->Stmts()) {
            for (auto s : *bg->Stmts()) {
                scan_for_return_variables(s, func_name, return_vars, func_def);
            }
        }
        break;
    }
    
    case uhdmnamed_begin: {
        const named_begin* nbg = any_cast<const named_begin*>(stmt);
        if (nbg && nbg->Stmts()) {
            for (auto s : *nbg->Stmts()) {
                scan_for_return_variables(s, func_name, return_vars, func_def);
            }
        }
        break;
    }
    
    case uhdmif_else: {
        const if_else* ie = any_cast<const if_else*>(stmt);
        if (ie) {
            if (ie->VpiStmt()) {
                scan_for_return_variables(ie->VpiStmt(), func_name, return_vars, func_def);
            }
            if (ie->VpiElseStmt()) {
                scan_for_return_variables(ie->VpiElseStmt(), func_name, return_vars, func_def);
            }
        }
        break;
    }
    
    case uhdmcase_stmt: {
        const case_stmt* cs = any_cast<const case_stmt*>(stmt);
        if (cs && cs->Case_items()) {
            for (auto item : *cs->Case_items()) {
                const case_item* ci = any_cast<const case_item*>(item);
                if (ci && ci->Stmt()) {
                    scan_for_return_variables(ci->Stmt(), func_name, return_vars, func_def);
                }
            }
        }
        break;
    }
    
    case uhdmfor_stmt: {
        const for_stmt* fs = any_cast<const for_stmt*>(stmt);
        if (fs && fs->VpiStmt()) {
            scan_for_return_variables(fs->VpiStmt(), func_name, return_vars, func_def);
        }
        break;
    }
    
    // Add other statement types as needed
    default:
        break;
    }
}


// New context-aware function processing implementation
UhdmImporter::FuncParamBind::FuncParamBind(UhdmImporter* i, const UHDM::task_func* f) : imp(i) {
    if (!f || !f->Param_assigns() || f->Param_assigns()->empty()) {
        // A function without its own parameters, called from inside one that
        // has them, must not see the caller's: push an empty frame.
        if (f && !imp->func_param_binds_.empty()) {
            imp->func_param_binds_.push_back({});
            pushed = true;
        }
        return;
    }
    std::map<std::string, RTLIL::SigSpec> m;
    if (imp->func_param_binding_.count(f)) {
        // Re-entered while its own parameter values are being computed: a
        // value that needs the function itself is not a constant here.
        imp->func_param_binds_.push_back(std::move(m));
        pushed = true;
        return;
    }
    imp->func_param_binding_.insert(f);
    // Values first, against the ENCLOSING bindings (an override may name an
    // outer parameter), then push.
    for (auto pa : *f->Param_assigns()) {
        if (!pa->Lhs() || !pa->Rhs()) continue;
        auto rhs = dynamic_cast<const UHDM::expr*>(pa->Rhs());
        if (!rhs) continue;
        // A value over a FORMAL (a VHDL `alias av : ... is v`, or `constant
        // n : integer := v'length`) is per call, bound by the inliner: read
        // here, outside any call, `v` was an unknown module signal and got a
        // fabricated 1-bit wire.
        std::function<bool(const UHDM::any*, int)> names_formal = [&](const UHDM::any* e, int d) -> bool {
            if (!e || d > 32) return false;
            if (auto r = dynamic_cast<const UHDM::ref_obj*>(e))
                return dynamic_cast<const UHDM::io_decl*>(r->Actual_group()) != nullptr;
            if (auto op = dynamic_cast<const UHDM::operation*>(e)) {
                if (op->Operands())
                    for (auto o : *op->Operands())
                        if (names_formal(o, d + 1)) return true;
                return false;
            }
            if (auto at = dynamic_cast<const UHDM::attribute_name*>(e))
                return names_formal(at->Prefix(), d + 1);
            // `constant size : natural := maximum(l'length, r'length)`.
            if (auto fc = dynamic_cast<const UHDM::tf_call*>(e)) {
                if (fc->Tf_call_args())
                    for (auto a : *fc->Tf_call_args())
                        if (names_formal(a, d + 1)) return true;
                return false;
            }
            return false;
        };
        if (names_formal(rhs, 0)) continue;
        RTLIL::SigSpec v = imp->import_expression(rhs);
        if (v.size() > 0 && v.is_fully_const())
            m[std::string(pa->Lhs()->VpiName())] = v;
    }
    imp->func_param_binding_.erase(f);
    imp->func_param_binds_.push_back(std::move(m));
    pushed = true;
}

RTLIL::SigSpec UhdmImporter::process_function_with_context(const function* func_def,
                                                          const std::vector<RTLIL::SigSpec>& args,
                                                          const func_call* call_site,
                                                          FunctionCallContext* parent_ctx) {
    FuncParamBind fpb_bind_(this, func_def);
    if (!func_def) {
        log_error("Function definition is null in process_function_with_context\n");
        return RTLIL::SigSpec();
    }
    
    std::string func_name = std::string(func_def->VpiName());
    
    // Check if all arguments are constant - if so, evaluate at compile time
    bool all_const = true;
    std::vector<RTLIL::Const> const_args;
    
    for (const auto& arg : args) {
        if (arg.is_fully_const()) {
            const_args.push_back(arg.as_const());
        } else {
            all_const = false;
            break;
        }
    }
    
    // An INTERFACE method reads the interface's members -- signals, not
    // constants -- so a call with no or only constant arguments must still
    // be inlined (`packet_if.pack()`, `packet_if.get_ack()`).
    if (all_const && func_def->VpiParent() &&
        func_def->VpiParent()->UhdmType() == uhdminterface_inst)
        all_const = false;
    // A function with static state returns a different value on each call.
    if (all_const && !function_static_state_vars(func_def).empty())
        all_const = false;
    // Nor one that reads or writes state outside itself: a VHDL protected
    // method or an impure function assigning its process's variables
    // (`t.initcrc4` has no argument at all).
    if (all_const && is_vhdl_source(func_def) && func_def->Stmt()) {
        std::set<std::string> ow;
        vhdl_outer_vars_written(func_def->Stmt(), ow);
        if (!ow.empty() || !vhdl_method_seed_members_.empty()) all_const = false;
    }
    if (all_const) {
        uhdm_trace("UHDM: Evaluating function %s at compile time (all arguments are constant)\n", func_name.c_str());
        std::map<std::string, RTLIL::Const> output_params;
        bool saved_hit = const_eval_hit_signal_;
        const_eval_hit_signal_ = false;
        RTLIL::Const result = evaluate_function_call(func_def, const_args, output_params);
        bool hit = const_eval_hit_signal_;
        const_eval_hit_signal_ = saved_hit || hit;
        if (!hit)
            return RTLIL::SigSpec(result);
        // The body read a SIGNAL: not a constant after all -- inline it.
        uhdm_trace("UHDM: function %s reads a signal; not folded\n", func_name.c_str());
        all_const = false;
    }

    // No module to inline into: a PACKAGE constant's value is evaluated with
    // module == nullptr (the direct call path has the same guard).  Reached
    // through a reference (import_ref_obj) to a deferred package constant,
    // inlining built its result wire in the null module -- SIGSEGV
    // (GhdlGna bug037 arith_addw_tb, PoC's config_private).  There is no
    // value to give it.
    if (!module) return RTLIL::SigSpec();

    // Create new context for this call
    FunctionCallContext ctx;
    ctx.function_name = func_name;
    ctx.instance_id = create_function_instance_id(func_name, call_site);
    ctx.arguments = args;
    ctx.call_site = call_site;
    ctx.func_def = func_def;
    ctx.call_depth = function_call_stack.getCallDepth(func_name);
    
    // Track constant values for parameters
    if (func_def->Io_decls()) {
        int arg_idx = 0;
        for (auto io_decl : *func_def->Io_decls()) {
            if (arg_idx < args.size()) {
                std::string param_name = std::string(io_decl->VpiName());
                if (args[arg_idx].is_fully_const()) {
                    ctx.const_wire_values[param_name] = args[arg_idx].as_const();
                    uhdm_trace("UHDM: Parameter %s has constant value %s\n",
                        param_name.c_str(), args[arg_idx].as_const().as_string().c_str());
                }
                arg_idx++;
            }
        }
    }
    
    // Extract source location
    std::string src_attr = call_site ? get_src_attribute(call_site) : get_src_attribute(func_def);
    ctx.source_file = "";
    ctx.source_line = 1;
    
    if (!src_attr.empty()) {
        size_t colon_pos = src_attr.find(':');
        if (colon_pos != std::string::npos) {
            ctx.source_file = src_attr.substr(0, colon_pos);
            size_t dot_pos = src_attr.find('.', colon_pos);
            if (dot_pos != std::string::npos) {
                std::string line_str = src_attr.substr(colon_pos + 1, dot_pos - colon_pos - 1);
                ctx.source_line = std::stoi(line_str);
            }
        }
    }
    
    // Check for recursion
    if (function_call_stack.isRecursive(func_name)) {
        uhdm_trace("UHDM: Recursive call to function %s detected (depth=%d)\n", 
            func_name.c_str(), ctx.call_depth);
        
        // For recursive calls with non-constant arguments, we need to limit depth
        // to prevent infinite recursion during synthesis.
        // With constant-parameter tracking, the recursion terminates naturally
        // when the guard condition (e.g. exp > 0) evaluates to const-false.
        // Allow up to 20 levels; non-terminating calls beyond that return X.
        if (ctx.call_depth > 20) { // Limit recursion depth for synthesis
            uhdm_trace("UHDM: Reached maximum recursion depth for %s, returning undefined\n", func_name.c_str());
            
            // Get return width
            int ret_width = 32; // Default
            if (func_def->Return()) {
                ret_width = get_width(func_def->Return(), current_instance);
            }
            
            return RTLIL::SigSpec(RTLIL::State::Sx, ret_width); // Return undefined
        }
        
        return handle_recursive_call(ctx, parent_ctx);
    }
    
    // Push context onto stack
    if (!function_call_stack.push(ctx)) {
        log_error("Function call stack overflow for %s\n", func_name.c_str());
        return RTLIL::SigSpec();
    }
    
    // Generate process for this function instance
    generate_process_for_context(ctx);
    
    // Pop context from stack
    function_call_stack.pop();
    
    // Return the result wire
    if (ctx.result_wire) {
        return RTLIL::SigSpec(ctx.result_wire);
    }
    
    return RTLIL::SigSpec();
}

// Create unique instance ID for a function call
std::string UhdmImporter::create_function_instance_id(const std::string& func_name,
                                                      const func_call* call_site) {
    // Extract source location for unique naming
    std::string src_attr = call_site ? get_src_attribute(call_site) : "";
    std::string filename;
    int line = 1;

    if (!src_attr.empty()) {
        size_t colon_pos = src_attr.find(':');
        if (colon_pos != std::string::npos) {
            filename = src_attr.substr(0, colon_pos);
            size_t dot_pos = src_attr.find('.', colon_pos);
            if (dot_pos != std::string::npos) {
                std::string line_str = src_attr.substr(colon_pos + 1, dot_pos - colon_pos - 1);
                line = std::stoi(line_str);
            }
        }
    }

    // Generate unique instance ID
    return function_call_stack.generateInstanceId(func_name, filename, line, function_instance_counter++);
}

// Handle recursive function calls
RTLIL::SigSpec UhdmImporter::handle_recursive_call(FunctionCallContext& ctx,
                                                   FunctionCallContext* parent_ctx) {
    uhdm_trace("UHDM: Handling recursive call to %s (instance: %s)\n", 
        ctx.function_name.c_str(), ctx.instance_id.c_str());
    
    // Create a unique result wire for this recursive instance
    std::string result_wire_name = stringf("$func_%s_result_%d", 
                                           ctx.function_name.c_str(), 
                                           function_instance_counter++);
    int width = 32; // Default width, should be extracted from function definition
    
    // Get actual return width from function
    if (ctx.func_def && ctx.func_def->Return()) {
        width = get_width(ctx.func_def->Return(), current_instance);
    }
    
    ctx.result_wire = module->addWire(RTLIL::escape_id(result_wire_name), width);
    
    // Push context and generate process
    if (!function_call_stack.push(ctx)) {
        log_error("Stack overflow in recursive call to %s\n", ctx.function_name.c_str());
        return RTLIL::SigSpec(ctx.result_wire);
    }
    
    // Generate the process for this recursive instance
    generate_process_for_context(ctx);
    
    // Pop context
    function_call_stack.pop();
    
    return RTLIL::SigSpec(ctx.result_wire);
}

static bool is_unconstrained_vector_ts(const UHDM::typespec* ts) {
    auto lt = dynamic_cast<const UHDM::logic_typespec*>(ts);
    return lt && lt->VpiVector() && (!lt->Ranges() || lt->Ranges()->empty()) && !lt->Elem_typespec();
}

// The width of a VHDL function returning an unconstrained STRING when every
// `return` in its body is a string literal of one length (`if k = 0 then
// return "hello"; else return "world"; end if;`), else -1.  Sized as one
// bit, a selection of its value (`g(n)(1 to 2)`, Surelog #4492) was out of
// range and fell back to naming a wire after the text (GhdlSynth paren9).
static int vhdl_string_return_width(const UHDM::any* s, UhdmImporter* imp, bool& ok) {
    if (!s || !ok) return -1;
    switch (s->UhdmType()) {
    case UHDM::uhdmreturn_stmt: {
        auto c = dynamic_cast<const UHDM::constant*>(any_cast<const UHDM::return_stmt*>(s)->VpiCondition());
        std::string v = c ? std::string(c->VpiValue()) : std::string();
        if (v.compare(0, 7, "STRING:") != 0) { ok = false; return -1; }
        return int(v.size() - 7) * 8;
    }
    case UHDM::uhdmbegin:
    case UHDM::uhdmnamed_begin: {
        int w = -1;
        if (auto stmts = imp->begin_block_stmts(s))
            for (auto c : *stmts) {
                int cw = vhdl_string_return_width(c, imp, ok);
                if (cw > 0) {
                    if (w > 0 && w != cw) ok = false;
                    w = cw;
                }
            }
        return w;
    }
    case UHDM::uhdmif_stmt:
        return vhdl_string_return_width(any_cast<const UHDM::if_stmt*>(s)->VpiStmt(), imp, ok);
    case UHDM::uhdmif_else: {
        auto ie = any_cast<const UHDM::if_else*>(s);
        int a = vhdl_string_return_width(ie->VpiStmt(), imp, ok);
        int b = vhdl_string_return_width(ie->VpiElseStmt(), imp, ok);
        if (a > 0 && b > 0 && a != b) ok = false;
        return a > 0 ? a : b;
    }
    case UHDM::uhdmcase_stmt: {
        int w = -1;
        if (auto items = any_cast<const UHDM::case_stmt*>(s)->Case_items())
            for (auto ci : *items) {
                int cw = vhdl_string_return_width(ci->Stmt(), imp, ok);
                if (cw > 0) {
                    if (w > 0 && w != cw) ok = false;
                    w = cw;
                }
            }
        return w;
    }
    case UHDM::uhdmassignment:
    case UHDM::uhdmnull_stmt:
        return -1;
    default:
        ok = false;   // a loop, a call, ...: the length is not evident
        return -1;
    }
}

int UhdmImporter::vhdl_unconstrained_return_width(const UHDM::function* f,
                                                  const std::vector<RTLIL::SigSpec>& args) {
    if (!f || !is_vhdl_source(f) || !f->Return() || !f->Return()->Typespec()) return -1;
    if (auto rt = f->Return()->Typespec()->Actual_typespec();
        rt && rt->UhdmType() == UHDM::uhdmstring_typespec) {
        bool ok = true;
        int w = vhdl_string_return_width(f->Stmt(), this, ok);
        return ok && w > 0 ? w : -1;
    }
    if (!is_unconstrained_vector_ts(f->Return()->Typespec()->Actual_typespec())) return -1;
    // What it RETURNS, when that is a constrained variable declared OUTSIDE
    // the function (a process variable, a protected body's state) seen
    // through bitwise operators: `return not r;` with `r :
    // std_logic_vector(5 downto 0)` was one bit, and `return crcreg;` (32
    // bits) took the width of its 4-bit argument.  A function-LOCAL sized by
    // a formal's range is left to the argument rule below.
    int w = -1;
    {
        std::function<int(const UHDM::any*)> ew = [&](const UHDM::any* e) -> int {
            if (!e) return -1;
            if (auto r = dynamic_cast<const UHDM::ref_obj*>(e)) {
                const UHDM::any* a = r->Actual_group();
                if (!a) return -1;
                // A CONSTRAINED formal sizes it too (`mix(p, r) return p xor
                // ...` with `p : std_logic_vector(3 downto 0)`).
                if (auto io = dynamic_cast<const UHDM::io_decl*>(a)) {
                    const UHDM::ref_typespec* rt = io->Typespec();
                    if (!rt || !rt->Actual_typespec() || is_unconstrained_vector_ts(rt->Actual_typespec()))
                        return -1;
                    int g = get_width_from_typespec(rt->Actual_typespec(), current_instance);
                    return g > 0 ? g : -1;
                }
                // ... or a formal reached through the function's own object
                // for it (Surelog binds `p` in the body to a variable, not to
                // the io_decl).
                if (f->Io_decls())
                    for (auto io : *f->Io_decls())
                        if (std::string_view(io->VpiName()) == std::string_view(r->VpiName())) {
                            const UHDM::ref_typespec* rt = io->Typespec();
                            if (!rt || !rt->Actual_typespec() ||
                                is_unconstrained_vector_ts(rt->Actual_typespec()))
                                return -1;
                            int g = get_width_from_typespec(rt->Actual_typespec(), current_instance);
                            return g > 0 ? g : -1;
                        }
                for (const UHDM::any* p = a->VpiParent(); p; p = p->VpiParent())
                    if (dynamic_cast<const UHDM::task_func*>(p)) return -1;
                auto ex = dynamic_cast<const UHDM::expr*>(a);
                if (!ex || !ex->Typespec() || is_unconstrained_vector_ts(ex->Typespec()->Actual_typespec()))
                    return -1;
                int g = get_width(a, current_instance);
                return g > 0 ? g : -1;
            }
            if (auto op = dynamic_cast<const UHDM::operation*>(e)) {
                if (!op->Operands() || op->Operands()->empty()) return -1;
                switch (op->VpiOpType()) {
                    case vpiNotOp: case vpiBitNegOp:
                        return ew((*op->Operands())[0]);
                    case vpiBitAndOp: case vpiBitOrOp: case vpiBitXorOp: case vpiBitXnorOp: {
                        int m = -1;
                        for (auto o : *op->Operands()) m = std::max(m, ew(o));
                        return m;
                    }
                    case vpiConcatOp: {
                        int sum = 0;
                        for (auto o : *op->Operands()) {
                            int k = ew(o);
                            if (k <= 0) return -1;
                            sum += k;
                        }
                        return sum;
                    }
                    default: return -1;
                }
            }
            return -1;
        };
        std::function<int(const UHDM::any*, int)> scan = [&](const UHDM::any* st, int d) -> int {
            if (!st || d > 32) return -1;
            if (auto rs = dynamic_cast<const UHDM::return_stmt*>(st)) return ew(rs->VpiCondition());
            const UHDM::VectorOfany* stmts = nullptr;
            if (auto b = dynamic_cast<const UHDM::begin*>(st)) stmts = b->Stmts();
            else if (auto nb = dynamic_cast<const UHDM::named_begin*>(st)) stmts = nb->Stmts();
            if (stmts)
                for (auto x : *stmts)
                    if (int k = scan(x, d + 1); k > 0) return k;
            return -1;
        };
        w = scan(f->Stmt(), 0);
    }
    if (w > 0) return w;
    if (f->Io_decls()) {
        size_t i = 0;
        for (auto io : *f->Io_decls()) {
            if (i >= args.size()) break;
            const UHDM::typespec* ts = io->Typespec() ? io->Typespec()->Actual_typespec() : nullptr;
            if (is_unconstrained_vector_ts(ts)) w = std::max(w, args[i].size());
            i++;
        }
    }
    return w > 0 ? w : -1;
}

// Generate process for a specific function context
RTLIL::Process* UhdmImporter::generate_process_for_context(const FunctionCallContext& ctx) {
    uhdm_trace("UHDM: Generating process for function %s (instance: %s)\n", 
        ctx.function_name.c_str(), ctx.instance_id.c_str());
    
    // Note: The context is already on the stack from process_function_with_context
    // No need to manage current_function_context as it's now tracked by the stack
    
    // Create a result wire for this context
    std::string result_wire_name = stringf("$%s_result", ctx.instance_id.c_str());
    int width = 32; // Default
    
    if (ctx.func_def && ctx.func_def->Return()) {
        width = get_width(ctx.func_def->Return(), current_instance);
    }
    if (int uw = vhdl_unconstrained_return_width(ctx.func_def, ctx.arguments); uw > 0)
        width = uw;
    
    RTLIL::Wire* result_wire = module->addWire(RTLIL::escape_id(result_wire_name), width);
    
    // Cast away const for compatibility with existing function
    FunctionCallContext& mutable_ctx = const_cast<FunctionCallContext&>(ctx);
    mutable_ctx.result_wire = result_wire;
    
    // Call the existing function with the context's information
    RTLIL::Process* proc = generate_function_process(ctx.func_def, ctx.function_name, 
                                    ctx.arguments, result_wire, ctx.call_site);
    
    return proc;
}

// Default argument values (LRM 13.5.3): `function int g(int p, int q = 3)`
// called as `g(4)`.  Every call site in the reader binds Tf_call_args()
// positionally against Io_decls(), so a call that OMITS trailing arguments
// left those formals unbound: the inlined body read nothing (`y = g(i)` had no
// driver) and the compile-time fold returned 0 (`localparam G = g(1)`).
// Before import, append each omitted trailing argument's default expression
// (the io_decl's vpiExpr) to the call's argument list, once, for every call in
// the design.  A call that omits an argument with no default is left alone.
void UhdmImporter::fill_default_call_args() {
    if (!uhdm_design || !uhdm_design->GetSerializer()) return;
    Serializer* s = uhdm_design->GetSerializer();
    int filled = 0;
    auto fill = [&](UHDM::tf_call* call, const UHDM::task_func* tf) {
        if (!call || !tf || !tf->Io_decls()) return;
        const auto& ios = *tf->Io_decls();
        size_t n = call->Tf_call_args() ? call->Tf_call_args()->size() : 0;
        if (n >= ios.size()) return;
        for (size_t k = n; k < ios.size(); k++)
            if (!ios[k] || !ios[k]->Expr()) return;   // omitted, no default
        VectorOfany* args = call->Tf_call_args();
        if (!args) { args = s->MakeAnyVec(); call->Tf_call_args(args); }
        for (size_t k = n; k < ios.size(); k++)
            args->push_back(const_cast<UHDM::any*>(static_cast<const UHDM::any*>(ios[k]->Expr())));
        filled++;
    };
    s->ForEachObject(uhdmfunc_call, [&](BaseClass* o) {
        auto fc = (UHDM::func_call*)o;
        fill(fc, fc->Function());
    });
    s->ForEachObject(uhdmtask_call, [&](BaseClass* o) {
        auto tc = (UHDM::task_call*)o;
        fill(tc, tc->Task());
    });
    if (filled && mode_debug)
        log("UHDM: filled default arguments of %d call(s)\n", filled);
}


// `t.m(args)` on a VHDL protected-type variable `t` (#2044): the method's
// function with the protected body's variables bound to `t`'s state wires
// `t.<member>` (made by create_block_local_wires).  It is imported as an
// ordinary call of that function, whose inliner seeds those variables with
// their in-flight values and writes back the ones the body assigns, as for
// any impure function that writes its process's variables.
RTLIL::SigSpec UhdmImporter::import_vhdl_protected_method_call(
        const UHDM::method_func_call* mc, const std::string& obj,
        const std::map<std::string, RTLIL::SigSpec>* input_mapping) {
    auto pr = dynamic_cast<const UHDM::ref_obj*>(mc->Prefix());
    const UHDM::class_defn* cd = pr ? vhdl_protected_class_of(pr->Actual_group()) : nullptr;
    if (!cd) return RTLIL::SigSpec();
    std::string scope = get_current_gen_scope();
    std::string base = scope.empty() ? obj : scope + "." + obj;
    struct Alias {
        std::map<std::string, RTLIL::Wire*>& nm;
        std::vector<std::pair<std::string, RTLIL::Wire*>> saved;
        std::vector<std::string> added;
        ~Alias() {
            for (auto& k : added) nm.erase(k);
            for (auto& kv : saved) nm[kv.first] = kv.second;
        }
    } alias{name_map, {}, {}};
    std::vector<std::string> members;
    for (auto mv : *cd->Variables()) {
        std::string m(mv->VpiName());
        auto it = name_map.find(base + "." + m);
        if (it == name_map.end() || !it->second) {
            log_error("%s: method '%s' of protected-type variable '%s': only a PROCESS variable of a "
                      "protected type is supported (a shared variable is not yet) (#2044)\n",
                      get_src_attribute(mc).c_str(), std::string(mc->VpiName()).c_str(), obj.c_str());
        }
        auto old = name_map.find(m);
        if (old != name_map.end()) alias.saved.push_back({m, old->second});
        else alias.added.push_back(m);
        name_map[m] = it->second;
        members.push_back(m);
    }
    auto saved_seed = vhdl_method_seed_members_;
    vhdl_method_seed_members_ = members;
    UHDM::Serializer* s = uhdm_design->GetSerializer();
    UHDM::func_call* tmp = s->MakeFunc_call();
    tmp->VpiName(mc->VpiName());
    tmp->Function(const_cast<UHDM::function*>(mc->Function()));
    tmp->VpiParent(const_cast<UHDM::any*>(mc->VpiParent()));
    tmp->VpiFile(mc->VpiFile());
    tmp->VpiLineNo(mc->VpiLineNo());
    tmp->VpiColumnNo(mc->VpiColumnNo());
    tmp->VpiEndLineNo(mc->VpiEndLineNo());
    tmp->VpiEndColumnNo(mc->VpiEndColumnNo());
    if (mc->Tf_call_args()) {
        UHDM::VectorOfany* args_vec = s->MakeAnyVec();
        for (auto a : *mc->Tf_call_args()) args_vec->push_back(a);
        tmp->Tf_call_args(args_vec);
    }
    RTLIL::SigSpec r = import_expression(tmp, input_mapping);
    vhdl_method_seed_members_ = saved_seed;
    return r;
}

YOSYS_NAMESPACE_END
