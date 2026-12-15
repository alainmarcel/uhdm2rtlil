/*
 *  yosys -- Yosys Open SYnthesis Suite
 *
 *  Copyright (C) 2024 The Yosys Authors
 *
 *  Permission to use, copy, modify, and/or distribute this software for any
 *  purpose with or without fee is hereby granted, provided that the above
 *  copyright notice and this permission notice appear in all copies.
 *
 *  THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 *  WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 *  MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 *  ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 *  WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 *  ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 *  OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 *
 */

/*
 * Process and statement handling for UHDM to RTLIL translation
 * 
 * This file handles the translation of SystemVerilog processes
 * (always blocks) and statements.
 */

#include "uhdm2rtlil.h"
#include <uhdm/UhdmListener.h>
#include <algorithm>
#include <functional>
#include <set>


YOSYS_NAMESPACE_BEGIN

// ============================================================================
// Helper functions to reduce code duplication
// ============================================================================

// Helper to safely cast to assignment
const UHDM::assignment* UhdmImporter::cast_to_assignment(const UHDM::any* stmt) {
    if (!stmt || stmt->VpiType() != vpiAssignment) return nullptr;
    return any_cast<const assignment*>(stmt);
}

// Helper to check VPI type
bool UhdmImporter::is_vpi_type(const UHDM::any* obj, int vpi_type) {
    return obj && obj->VpiType() == vpi_type;
}

// Create a temporary wire
RTLIL::SigSpec UhdmImporter::create_temp_wire(int width) {
    RTLIL::Wire* wire = module->addWire(NEW_ID, width);
    return wire;
}

// Create equality comparison cell
RTLIL::SigSpec UhdmImporter::create_eq_cell(const RTLIL::SigSpec& a, const RTLIL::SigSpec& b, const UHDM::any* src) {
    RTLIL::Wire* wire = module->addWire(NEW_ID, 1);
    if (src) add_src_attribute(wire->attributes, src);
    RTLIL::SigSpec result = wire;
    RTLIL::Cell* cell = module->addEq(NEW_ID, a, b, result);
    if (src) add_src_attribute(cell->attributes, src);
    return result;
}

// Create AND cell
RTLIL::SigSpec UhdmImporter::create_and_cell(const RTLIL::SigSpec& a, const RTLIL::SigSpec& b, const UHDM::any* src) {
    RTLIL::Wire* wire = module->addWire(NEW_ID, 1);
    if (src) add_src_attribute(wire->attributes, src);
    RTLIL::SigSpec result = wire;
    RTLIL::Cell* cell = module->addAnd(NEW_ID, a, b, result);
    if (src) add_src_attribute(cell->attributes, src);
    return result;
}

// Create OR cell
RTLIL::SigSpec UhdmImporter::create_or_cell(const RTLIL::SigSpec& a, const RTLIL::SigSpec& b, const UHDM::any* src) {
    RTLIL::Wire* wire = module->addWire(NEW_ID, 1);
    if (src) add_src_attribute(wire->attributes, src);
    RTLIL::SigSpec result = wire;
    RTLIL::Cell* cell = module->addOr(NEW_ID, a, b, result);
    if (src) add_src_attribute(cell->attributes, src);
    return result;
}

// Create NOT cell
RTLIL::SigSpec UhdmImporter::create_not_cell(const RTLIL::SigSpec& a, const UHDM::any* src) {
    RTLIL::Wire* wire = module->addWire(NEW_ID, 1);
    if (src) add_src_attribute(wire->attributes, src);
    RTLIL::SigSpec result = wire;
    RTLIL::Cell* cell = module->addNot(NEW_ID, a, result);
    if (src) add_src_attribute(cell->attributes, src);
    return result;
}

// Create MUX cell
RTLIL::SigSpec UhdmImporter::create_mux_cell(const RTLIL::SigSpec& sel, const RTLIL::SigSpec& b, const RTLIL::SigSpec& a, int width) {
    if (width == 0) width = std::max(a.size(), b.size());
    RTLIL::SigSpec result = create_temp_wire(width);
    module->addMux(NEW_ID, a, b, sel, result);
    return result;
}

UHDM::VectorOfany *UhdmImporter::begin_block_stmts(const any *stmt)
{
    // `begin` and `named_begin` are SEPARATE UHDM classes, not a base/derived
    // pair: any_cast between them yields null.  Dispatch on VpiType and cast
    // each to its own type, and never assume "not a begin" means named_begin —
    // a caller that reaches here with some other statement would otherwise
    // dereference a null.
    UHDM::VectorOfany *stmts = nullptr;
    if (!stmt)
        return nullptr;
    if (stmt->VpiType() == vpiBegin) {
        if (const UHDM::begin *begin_stmt = any_cast<const UHDM::begin *>(stmt))
            if (begin_stmt->Stmts() && !begin_stmt->Stmts()->empty())
                stmts = begin_stmt->Stmts();
    } else if (stmt->VpiType() == vpiNamedBegin) {
        if (const UHDM::named_begin *begin_stmt = any_cast<const UHDM::named_begin *>(stmt))
            if (begin_stmt->Stmts() && !begin_stmt->Stmts()->empty())
                stmts = begin_stmt->Stmts();
    }
    return stmts;
}

// Process assignment to get LHS and RHS
void UhdmImporter::process_assignment_lhs_rhs(const UHDM::assignment* assign, RTLIL::SigSpec& lhs, RTLIL::SigSpec& rhs) {
    if (!assign) return;
    
    auto lhs_expr = assign->Lhs();
    auto rhs_expr = assign->Rhs();
    
    if (lhs_expr) lhs = import_expression(any_cast<const expr*>(lhs_expr));
    if (rhs_expr) rhs = import_expression(any_cast<const expr*>(rhs_expr));
}


// Extract assigned signals from a single LHS expression. Handles ref_obj,
// net_bit, part_select, indexed_part_select, bit_select, hier_path, and
// concatenation operations (`{a, b[hi:lo], c[idx]} <= rhs`) by recursing on
// each concat operand. Caller pushes results into `signals`.
void UhdmImporter::extract_lhs_signals(const expr* lhs_expr, std::vector<AssignedSignal>& signals) {
    if (!lhs_expr) return;

    // Concat LHS: recurse on each operand so the temp-wire setup allocates
    // a `$0\<base>` for each base wire written through the concat.
    if (lhs_expr->VpiType() == vpiOperation) {
        auto op = any_cast<const operation*>(lhs_expr);
        if (op && op->VpiOpType() == vpiConcatOp) {
            if (auto operands = op->Operands()) {
                for (auto operand : *operands) {
                    if (auto op_expr = dynamic_cast<const expr*>(operand)) {
                        extract_lhs_signals(op_expr, signals);
                    }
                }
            }
            return;
        }
    }

    AssignedSignal sig;
    sig.lhs_expr = lhs_expr;

    if (lhs_expr->VpiType() == vpiRefObj) {
        auto ref = any_cast<const ref_obj*>(lhs_expr);
        sig.name = std::string(ref->VpiName());
        sig.is_part_select = false;
        signals.push_back(sig);
    } else if (lhs_expr->VpiType() == vpiNetBit) {
        auto net_bit = any_cast<const UHDM::net_bit*>(lhs_expr);
        sig.name = std::string(net_bit->VpiName());
        sig.is_part_select = false;
        signals.push_back(sig);
    } else if (lhs_expr->VpiType() == vpiIndexedPartSelect) {
        auto indexed_part_sel = any_cast<const indexed_part_select*>(lhs_expr);
        sig.is_part_select = true;
        if (!indexed_part_sel->VpiName().empty())
            sig.name = std::string(indexed_part_sel->VpiName());
        signals.push_back(sig);
    } else if (lhs_expr->VpiType() == vpiPartSelect) {
        auto part_sel = any_cast<const part_select*>(lhs_expr);
        sig.is_part_select = true;
        if (auto parent = part_sel->VpiParent()) {
            if (parent->VpiType() == vpiRefObj) {
                auto ref = any_cast<const ref_obj*>(parent);
                sig.name = std::string(ref->VpiName());
            } else if (!parent->VpiName().empty()) {
                sig.name = std::string(parent->VpiName());
            }
        }
        if (sig.name.empty() && !part_sel->VpiDefName().empty())
            sig.name = std::string(part_sel->VpiDefName());
        if (sig.name.empty() && !part_sel->VpiName().empty())
            sig.name = std::string(part_sel->VpiName());
        signals.push_back(sig);
    } else if (lhs_expr->VpiType() == vpiBitSelect) {
        auto bit_sel = any_cast<const bit_select*>(lhs_expr);
        sig.is_part_select = true;
        if (!bit_sel->VpiName().empty()) {
            sig.name = std::string(bit_sel->VpiName());
        } else if (auto parent = bit_sel->VpiParent()) {
            if (parent->VpiType() == vpiRefObj) {
                auto ref = any_cast<const ref_obj*>(parent);
                sig.name = std::string(ref->VpiName());
            } else if (!parent->VpiName().empty()) {
                sig.name = std::string(parent->VpiName());
            }
        }
        if (!sig.name.empty()) {
            auto idx = bit_sel->VpiIndex();
            bool is_const_idx = idx && idx->VpiType() == vpiConstant;
            if (!is_const_idx) {
                RTLIL::IdString mem_id = uid(RTLIL::escape_id(sig.name));
                if (!module->memories.count(mem_id) &&
                    expanded_array_low(sig.name) >= 0) {
                    return;
                }
                // A dynamic row write into a PACKED array -- one flat wire, no
                // element wires, no `$mem` (`logic [P.RAS_SIZE-1:0][P.XLEN-1:0]
                // memory; memory[Ptr] <= PCLinkE`, CORE-V Wally's RASPredictor).
                // Keeping the LHS expression here made the FF temp from the
                // READ of that select -- a 64-bit `$shiftx` output wire -- so
                // the sync rule updated the aux wire and `memory` was never
                // driven at all: 1024 undriven bits and `RASPCF` stuck at 0.
                // Null the expression so the temp is the full base wire, which
                // is what emit_dynamic_packed_select_write writes into.
                if (!module->memories.count(mem_id) &&
                    module->wire(RTLIL::escape_id(sig.name)))
                    sig.lhs_expr = nullptr;
            }
        }
        signals.push_back(sig);
    } else if (lhs_expr->VpiType() == vpiVarSelect) {
        // `dout_array[0][1]` inside a concat LHS — a bit of an array element.
        // For a comb-only array (expanded to per-element wires) with a constant
        // element index, target the element wire `<base>[idx]` so the write
        // reaches its `$0\` temp; otherwise fall back to the base name
        // (mem2reg_test6: `{dout_array[0][1], dout_array[0][0]} = ...`).
        auto vs = any_cast<const var_select*>(lhs_expr);
        sig.is_part_select = true;
        std::string base = std::string(vs->VpiName());
        if (vs->Exprs() && !vs->Exprs()->empty()) {
            auto e0 = (*vs->Exprs())[0];
            if (e0 && e0->VpiType() == vpiConstant) {
                RTLIL::SigSpec idx = import_constant(any_cast<const constant*>(e0));
                if (idx.is_fully_const()) {
                    std::string elem = base + "[" + std::to_string(idx.as_const().as_int()) + "]";
                    if (module->wire(RTLIL::escape_id(elem))) sig.name = elem;
                }
            }
            // The element index of a concat operand need not be a LITERAL: a
            // GENVAR arrives as a ref_obj bound to the per-generate-instance
            // `parameter` that carries the iteration value, so only
            // import_expression resolves it.  OpenC910's ct_prio writes its
            // whole priority matrix that way --
            //   for (i = 0; i < NUM; i = i + 1) begin : PRIO_MATRIX_GEN
            //     always @(posedge clk or negedge rst_b)
            //       if (!rst_b)
            //         {prio[i][NUM-1:0], unused[i][NUM-1:0]} <= ... << i;
            // -- and with the index unresolved the BARE array name was
            // reported.  `prio` is a per-element array (every access has a
            // constant index, so it is not a $mem and there is no \prio wire),
            // so the async-reset temp-wire setup aborted the whole read with
            // "Signal prio not found in module": 9 ct_ciu_* rows.  The
            // non-concat path in extract_assigned_signals already folds the
            // index this way; gate on the array being expanded so a base that
            // IS a wire or a memory keeps the old behaviour and no name is
            // handed to import_expression that could be fabricated.
            if (sig.name.empty() && !base.empty() && expanded_array_low(base) >= 0 &&
                !module->wire(RTLIL::escape_id(base)) &&
                !module->memories.count(uid(RTLIL::escape_id(base)))) {
                RTLIL::SigSpec idx;
                if (auto ie = dynamic_cast<const expr*>((*vs->Exprs())[0]))
                    idx = import_expression(ie);
                if (idx.size() > 0 && idx.is_fully_const()) {
                    std::string elem = base + "[" + std::to_string(idx.as_const().as_int()) + "]";
                    if (module->wire(RTLIL::escape_id(elem)) || find_wire_in_scope(elem))
                        sig.name = elem;
                }
            }
        }
        if (sig.name.empty()) sig.name = base;
        signals.push_back(sig);
    } else if (lhs_expr->VpiType() == vpiHierPath) {
        auto hp = any_cast<const hier_path*>(lhs_expr);
        sig.is_part_select = false;
        std::string full_name = std::string(hp->VpiName());
        // A hier_path LHS may carry a trailing part-select whose index is an
        // expression, e.g. `sub.req.wdt[i*8+:8]` (an unrolled byte loop in the
        // degu SoC tcb register/logsize modules).  VpiName then contains the raw
        // `[i * 8+:8]` text — spaces and all — which is NOT a legal RTLIL
        // identifier, so escape_id() below would abort.  Strip the part-select
        // to the base signal name (`sub.req.wdt`) and mark it a part-select; the
        // slice itself is resolved later when the assignment RHS/LHS is imported.
        if (size_t br = full_name.find('['); br != std::string::npos) {
            full_name = full_name.substr(0, br);
            sig.is_part_select = true;
        }
        std::string base;
        size_t dot_pos = full_name.find('.');
        if (dot_pos != std::string::npos)
            base = full_name.substr(0, dot_pos);
        else
            base = full_name;
        RTLIL::Wire* base_w = base.empty() ? nullptr :
            module->wire(RTLIL::escape_id(base));
        bool base_is_wire = base_w != nullptr &&
            !base_w->attributes.count(uid(RTLIL::escape_id("is_interface")));
        bool full_is_wire = !full_name.empty() &&
            module->wire(RTLIL::escape_id(full_name)) != nullptr;
        if (full_is_wire && !base_is_wire)
            sig.name = full_name;
        else
            sig.name = base;
        // A trailing bit-select with a RUNTIME index (`map.a[adr]` — rp32
        // r5p_csr's union-member CSR write): the touched bits are unknowable
        // at scan time, and importing the LHS expression READS it (the
        // $shiftx aux wire), so the SSA always_ff path registered the aux
        // instead of the base and the write became a combinational
        // self-loop.  Force the full-wire temp; the dynamic write handler
        // masks into it.
        if (hp->Path_elems() && !hp->Path_elems()->empty()) {
            auto last_pe = hp->Path_elems()->back();
            if (last_pe->UhdmType() == uhdmbit_select) {
                auto lbs = any_cast<const bit_select*>(last_pe);
                if (lbs->VpiIndex()) {
                    RTLIL::SigSpec is = import_expression(
                        dynamic_cast<const UHDM::expr*>(lbs->VpiIndex()));
                    if (is.size() == 0 || !is.is_fully_const())
                        sig.lhs_expr = nullptr;
                }
            }
        }
        signals.push_back(sig);
    }
}

void UhdmImporter::collect_for_loop_var_names(const any* stmt, std::set<std::string>& names) {
    if (!stmt) return;
    switch (stmt->VpiType()) {
        case vpiFor: {
            auto for_loop = any_cast<const for_stmt*>(stmt);
            if (for_loop->VpiForInitStmts())
                for (auto s : *for_loop->VpiForInitStmts())
                    if (s->VpiType() == vpiAssignment)
                        if (auto ia = any_cast<const assignment*>(s))
                            if (ia->Lhs() && !ia->Lhs()->VpiName().empty())
                                names.insert(std::string(ia->Lhs()->VpiName()));
            collect_for_loop_var_names(for_loop->VpiStmt(), names);
            break;
        }
        case vpiForeachStmt: {
            auto fe = any_cast<const UHDM::foreach_stmt*>(stmt);
            if (fe->VpiLoopVars())
                for (auto lv : *fe->VpiLoopVars())
                    if (lv && !lv->VpiName().empty()) names.insert(std::string(lv->VpiName()));
            collect_for_loop_var_names(fe->VpiStmt(), names);
            break;
        }
        case vpiBegin:
        case vpiNamedBegin: {
            if (auto stmts = begin_block_stmts(stmt))
                for (auto s : *stmts) collect_for_loop_var_names(s, names);
            break;
        }
        case vpiIf: {
            auto if_st = any_cast<const if_stmt*>(stmt);
            collect_for_loop_var_names(if_st->VpiStmt(), names);
            break;
        }
        case vpiIfElse: {
            auto ie = any_cast<const if_else*>(stmt);
            collect_for_loop_var_names(ie->VpiStmt(), names);
            collect_for_loop_var_names(ie->VpiElseStmt(), names);
            break;
        }
        case vpiCase: {
            auto cs = any_cast<const case_stmt*>(stmt);
            if (cs->Case_items())
                for (auto item : *cs->Case_items())
                    collect_for_loop_var_names(item->Stmt(), names);
            break;
        }
        default: break;
    }
}

int UhdmImporter::expanded_array_low(const std::string& base_name) {
    if (base_name.empty() || !module) return -1;
    for (int probe = 0; probe <= 64; probe++) {
        std::string en = base_name + "[" + std::to_string(probe) + "]";
        if (name_map.count(en) || module->wire(RTLIL::escape_id(en)) ||
            find_wire_in_scope(en))
            return probe;
    }
    return -1;
}

// The REAL base name of an expanded unpacked array: `name` itself when
// `\name[low]` is a module wire, else the scoped base (`<gen scope>.name`) of
// the element wire that `name[low]` resolves to.  An array declared INSIDE a
// generate scope has its element wires under the scoped name (`\BP.arr[0]`)
// while every LHS names it bare (`arr`); the collectors and writers that walk
// `\<base>[k]` with the bare name then see NO elements -- the reset loop
// registered "all 0 elements", no `$0\` temp was made, and the dynamic write
// fell through to a dangling temp (biriscv_npc's BTB: allocated on a miss,
// looked up as empty forever).  Empty when `name` is not an expanded array.
std::string UhdmImporter::expanded_array_base(const std::string& name) {
    if (name.empty() || !module) return "";
    for (int probe = 0; probe <= 64; probe++) {
        std::string en = name + "[" + std::to_string(probe) + "]";
        if (module->wire(RTLIL::escape_id(en))) return name;
        RTLIL::Wire* w = name_map.count(en) ? name_map[en] : find_wire_in_scope(en);
        if (!w) continue;
        std::string wn = RTLIL::unescape_id(w->name);
        std::string suffix = "[" + std::to_string(probe) + "]";
        if (wn.size() > suffix.size() &&
            wn.compare(wn.size() - suffix.size(), suffix.size(), suffix) == 0)
            return wn.substr(0, wn.size() - suffix.size());
        return name;
    }
    return "";
}

int UhdmImporter::const_cond_value(const any* cond) {
    if (!cond) return -1;
    // A constant REAL guard is true when NONZERO (`localparam real Q = 0.25;
    // if (Q)`); read through parse_vpi_value_to_int below it rounds to 0 and
    // the live arm was folded away as dead (tests/simple/real_cond.v).
    {
        double rv = 0.0;
        bool saw_real = false;
        if (try_eval_real(cond, rv, saw_real) && saw_real) return rv != 0.0 ? 1 : 0;
    }
    // Constant literal (`if (1'b0)`).
    if (cond->VpiType() == vpiConstant) {
        RTLIL::SigSpec s = import_constant(any_cast<const constant*>(cond));
        if (s.is_fully_const())
            return s.as_const().is_fully_zero() ? 0 : 1;
        return -1;
    }
    // Parameter reference (`if (FPGA_ALTERA)`), resolved without creating cells.
    if (cond->VpiType() == vpiRefObj) {
        auto r = any_cast<const ref_obj*>(cond);
        if (auto act = r->Actual_group())
            if (act->UhdmType() == uhdmparameter) {
                std::string v = std::string(any_cast<const parameter*>(act)->VpiValue());
                if (!v.empty())
                    return parse_vpi_value_to_int(v) == 0 ? 0 : 1;
            }
        std::string nm = std::string(r->VpiName());
        RTLIL::IdString pid = uid(RTLIL::escape_id(nm));
        if (module && module->parameter_default_values.count(pid))
            return module->parameter_default_values.at(pid).is_fully_zero() ? 0 : 1;
    }
    // Struct-parameter FIELD guard (`if (CVA6Cfg.RVH)`): a hier_path whose base
    // is a struct-typed parameter.  eval_param_struct_field resolves the field to
    // a constant so a register assigned ONLY under a compile-time-false field
    // guard (CVA6 cva6_ptw.sv gpaddr_q under `if (CVA6Cfg.RVH)` with RVH==0, in
    // BOTH the reset and clocked branches) is recognized as dead and dropped —
    // otherwise it becomes an async-reset FF with a non-constant reset value that
    // proc/PROC_ARST rejects.
    if (cond->UhdmType() == uhdmhier_path) {
        auto hp = any_cast<const hier_path*>(cond);
        std::string v = eval_param_struct_field(hp);
        if (!v.empty())
            return std::strtoll(v.c_str(), nullptr, 10) == 0 ? 0 : 1;
        // eval_param_struct_field walks the typespec itself and gives up on
        // some shapes that import_hier_path still folds — a NESTED field of a
        // deep-hierarchy struct parameter (hpdcache_memctrl's
        // `HPDcacheCfg.u.eccEn`, eccEn == 0) resolves there but not here, and
        // the guard then never folds: data_flush_read_q is assigned ONLY under
        // it and never in the reset branch, so it survives as an async-reset FF
        // with no constant reset value and PROC_ARST rejects the whole process
        // ("yields non-constant value 1'm").  Fall back to the expression
        // importer, but ONLY when the path's base is a parameter — a field read
        // off a real signal must not be folded away, and that restriction also
        // keeps this from emitting cells for anything but a constant.
        if (hp->Path_elems() && !hp->Path_elems()->empty()) {
            if (auto bref = dynamic_cast<const ref_obj*>((*hp->Path_elems())[0])) {
                const any* a = bref->Actual_group();
                bool base_is_param = a && a->UhdmType() == uhdmparameter;
                if (!base_is_param && current_instance && !a) {
                    // Deep re-passed parameters can be left unlinked; recover by
                    // name, the same way eval_param_struct_field does.
                    std::string bn = std::string(bref->VpiName());
                    if (current_instance->Parameters())
                        for (auto p : *current_instance->Parameters())
                            if (std::string(p->VpiName()) == bn &&
                                p->UhdmType() == uhdmparameter) { base_is_param = true; break; }
                }
                // An element index that is not a constant yet -- the variable
                // of an enclosing `for` the unroll has not bound
                // (`for (int k...) if (Info[k].a)`, otp_ctrl) -- cannot fold
                // here, and importing it anyway fabricates a 1-bit wire named
                // after the loop variable plus the `$eq`/`$mux` cells that
                // select on it (#1927).
                if (base_is_param)
                    for (auto pe : *hp->Path_elems())
                        if (pe->UhdmType() == uhdmbit_select &&
                            offset_is_dynamic(
                                any_cast<const bit_select*>(pe)->VpiIndex())) {
                            base_is_param = false;
                            break;
                        }
                if (base_is_param) {
                    bool saved = force_const_fold;
                    force_const_fold = true;
                    RTLIL::SigSpec s = import_expression(hp);
                    force_const_fold = saved;
                    if (s.is_fully_const())
                        return s.as_const().is_fully_zero() ? 0 : 1;
                }
            }
        }
    }
    // Logical operations over resolvable constants (`if (!CVA6Cfg.RVC)` in CVA6
    // branch_unit, `if (FPGA_EN && FPGA_ALTERA)` in cva6_fifo_v3) — fold
    // recursively, still without creating cells.  Short-circuit so one
    // resolvable dominant operand (0 for &&, 1 for ||) suffices.
    if (cond->UhdmType() == uhdmoperation) {
        auto op = any_cast<const operation*>(cond);
        auto ops = op->Operands();
        if (!ops || ops->empty()) return -1;
        int a0 = const_cond_value((*ops)[0]);
        switch (op->VpiOpType()) {
        case vpiNotOp:
            return a0 < 0 ? -1 : (a0 ? 0 : 1);
        case vpiLogAndOp: {
            if (ops->size() < 2) return -1;
            int a1 = const_cond_value((*ops)[1]);
            if (a0 == 0 || a1 == 0) return 0;
            if (a0 == 1 && a1 == 1) return 1;
            return -1;
        }
        case vpiLogOrOp: {
            if (ops->size() < 2) return -1;
            int a1 = const_cond_value((*ops)[1]);
            if (a0 == 1 || a1 == 1) return 1;
            if (a0 == 0 && a1 == 0) return 0;
            return -1;
        }
        default: return -1;
        }
    }
    return -1;
}

void UhdmImporter::collect_live_assigned_signals(const any* stmt, bool live,
                                                 std::set<std::string>& out,
                                                 bool fold_guards) {
    if (!stmt) return;
    switch (stmt->VpiType()) {
        case vpiAssignment: {
            if (!live) break;
            auto a = any_cast<const assignment*>(stmt);
            if (a->Lhs() && !a->Lhs()->VpiName().empty()) {
                // Record the LHS name AND every dot-prefix of it: a struct-FIELD
                // write (`branch_exception_o.cause = …`, hier_path LHS) has
                // VpiName "branch_exception_o.cause", but the temp-wire pre-pass
                // (extract_assigned_signals) records the BASE wire name
                // ("branch_exception_o") — the prune compares against that name,
                // so a base assigned only through its fields must still count as
                // assigned.
                std::string nm = std::string(a->Lhs()->VpiName());
                out.insert(nm);
                for (size_t dot = nm.rfind('.'); dot != std::string::npos;
                     dot = nm.rfind('.'))
                    { nm = nm.substr(0, dot); out.insert(nm); }
            }
            break;
        }
        case vpiBegin:
        case vpiNamedBegin:
            if (auto stmts = begin_block_stmts(stmt))
                for (auto s : *stmts)
                    collect_live_assigned_signals(s, live, out, fold_guards);
            break;
        case vpiIf: {
            auto ist = any_cast<const if_stmt*>(stmt);
            bool tk = live;
            if (fold_guards && live && const_cond_value(ist->VpiCondition()) == 0)
                tk = false;
            collect_live_assigned_signals(ist->VpiStmt(), tk, out, fold_guards);
            break;
        }
        case vpiIfElse: {
            auto ie = any_cast<const if_else*>(stmt);
            bool tk = live, ek = live;
            if (fold_guards && live) {
                int c = const_cond_value(ie->VpiCondition());
                if (c == 0) tk = false;
                else if (c == 1) ek = false;
            }
            collect_live_assigned_signals(ie->VpiStmt(), tk, out, fold_guards);
            collect_live_assigned_signals(ie->VpiElseStmt(), ek, out, fold_guards);
            break;
        }
        case vpiFor:
            collect_live_assigned_signals(any_cast<const for_stmt*>(stmt)->VpiStmt(),
                                          live, out, fold_guards);
            break;
        case vpiForeachStmt:
            collect_live_assigned_signals(any_cast<const UHDM::foreach_stmt*>(stmt)->VpiStmt(),
                                          live, out, fold_guards);
            break;
        case vpiCase: {
            auto cs = any_cast<const case_stmt*>(stmt);
            if (cs->Case_items())
                for (auto item : *cs->Case_items())
                    collect_live_assigned_signals(item->Stmt(), live, out,
                                                  fold_guards);
            break;
        }
        default: break;
    }
}

bool UhdmImporter::offset_is_dynamic(const UHDM::any* e) {
    if (!e) return false;
    if (e->VpiType() == vpiConstant) return false;
    if (e->VpiType() == vpiOperation) {
        auto op = any_cast<const operation*>(e);
        if (op->Operands())
            for (auto o : *op->Operands())
                if (offset_is_dynamic(o)) return true;
        return false;
    }
    if (e->VpiType() == vpiRefObj) {
        auto r = any_cast<const ref_obj*>(e);
        // A genvar / loop var already substituted (in loop_values) folds to a
        // constant on import, so it is NOT dynamic here (imd_val_q's `arr[i]`).
        if (loop_values.count(std::string(r->VpiName()))) return false;
        const UHDM::any* act = r->Actual_group();
        if (act && (act->UhdmType() == uhdmparameter ||
                    act->UhdmType() == uhdmenum_const ||
                    act->UhdmType() == uhdmconstant))
            return false;   // compile-time constant
        return true;        // net / variable / not-yet-unrolled for-loop var
    }
    return true;            // bit/part/var-selects etc. index a runtime signal
}

void confine_listener_to_def(UHDM::UhdmListener& l, const UHDM::design* d,
                             const UHDM::any* def);

// Every elaborated scope of the design -- instances, instance arrays,
// generate-scope arrays and generate scopes -- collected once.
static void collect_elab_scopes(const UHDM::any* x, std::vector<const UHDM::any*>& out) {
    if (!x) return;
    out.push_back(x);
    auto all = [&](auto* vec) {
        if (vec)
            for (auto y : *vec) collect_elab_scopes(y, out);
    };
    if (auto mi = dynamic_cast<const UHDM::module_inst*>(x)) {
        all(mi->Modules());
        all(mi->Module_arrays());
        all(mi->Interfaces());
        all(mi->Interface_arrays());
        all(mi->Programs());
        all(mi->Program_arrays());
        all(mi->Gen_scope_arrays());
    } else if (auto ga = dynamic_cast<const UHDM::gen_scope_array*>(x)) {
        all(ga->Gen_scopes());
    } else if (auto gs = dynamic_cast<const UHDM::gen_scope*>(x)) {
        all(gs->Modules());
        all(gs->Module_arrays());
        all(gs->Interfaces());
        all(gs->Interface_arrays());
        all(gs->Programs());
        all(gs->Program_arrays());
        all(gs->Gen_scope_arrays());
    } else if (auto ma = dynamic_cast<const UHDM::module_array*>(x)) {
        all(ma->Modules());
    }
}

// Marks every elaborated scope of the design that is not `scope` itself or
// one of its own generate scopes as visited, so a listener started on
// `scope` stays in its own module.  The listener otherwise climbs into
// other instances through reference links (a parameter's typespec, the
// Actual of a ref_obj) and walks them whole: a scan of one instance became
// a scan of the elaborated design, for every instance (half of read_uhdm's
// time on Earlgrey).
void UhdmImporter::confine_listener_to_scope(UHDM::UhdmListener& l, const UHDM::any* scope) {
    if (!elab_scopes_built_) {
        elab_scopes_built_ = true;
        if (uhdm_design && uhdm_design->TopModules())
            for (auto m : *uhdm_design->TopModules()) collect_elab_scopes(m, elab_scopes_);
    }
    std::set<const UHDM::any*> own;
    std::vector<const UHDM::any*> todo = {scope};
    while (!todo.empty()) {
        const UHDM::any* x = todo.back();
        todo.pop_back();
        if (!own.insert(x).second) continue;
        const UHDM::VectorOfgen_scope_array* arrays = nullptr;
        if (auto mi = dynamic_cast<const UHDM::module_inst*>(x)) {
            if (x != scope) continue;
            arrays = mi->Gen_scope_arrays();
        } else if (auto gs = dynamic_cast<const UHDM::gen_scope*>(x)) {
            arrays = gs->Gen_scope_arrays();
        }
        if (arrays)
            for (auto ga : *arrays) {
                own.insert(ga);
                if (ga->Gen_scopes())
                    for (auto gs : *ga->Gen_scopes()) todo.push_back(gs);
            }
    }
    auto& v = l.getVisited();
    for (auto x : elab_scopes_)
        if (!own.count(x)) v.insert(x);
}

// Is `name` -- the variable of the `for` loop `loop` -- read only inside `for`
// loops over that same variable, in the whole module?  Then every read sees a
// per-iteration constant and its post-loop value is never observed: the
// process must not assign it.  Writing it anyway made a module-level
// `integer i` a register driven by every always block that loops over it
// (checkrtl: multidriven + stuck) and, in an always_latch, a variable with no
// latch that proc_dlatch rejects (issue #1742).
bool UhdmImporter::loop_var_dead(const UHDM::any* loop, const std::string& name) {
    if (!loop || name.empty()) return false;
    const UHDM::any* owner = loop;
    while (owner && owner->UhdmType() != uhdmmodule_inst &&
           owner->UhdmType() != uhdminterface_inst && owner->UhdmType() != uhdmprogram)
        owner = owner->VpiParent();
    if (!owner) return false;
    auto key = std::make_pair(owner, name);
    auto it = loop_var_dead_cache_.find(key);
    if (it != loop_var_dead_cache_.end()) {
        if (it->second && module) dead_loop_vars_[module].insert(name);
        return it->second;
    }
    auto live = loop_var_live_.find(owner);
    if (live == loop_var_live_.end()) {
        // One walk of the module: every name read outside a `for` over it.
        struct ReadFinder : public UHDM::UhdmListener {
            std::vector<std::vector<std::string>> loops;   // vars of the enclosing fors
            std::set<std::string> live;
            bool in_loop_of(const std::string& n) const {
                for (auto& l : loops)
                    for (auto& v : l) if (v == n) return true;
                return false;
            }
            void enterFor_stmt(const UHDM::for_stmt* const f) override {
                std::vector<std::string> v;
                if (f->VpiForInitStmts())
                    for (auto s0 : *f->VpiForInitStmts())
                        if (auto a = dynamic_cast<const UHDM::assignment*>(s0))
                            if (a->Lhs()) v.push_back(std::string(a->Lhs()->VpiName()));
                loops.push_back(v);
            }
            void leaveFor_stmt(const UHDM::for_stmt* const) override { loops.pop_back(); }
            void see(const UHDM::any* r) {
                std::string n(r->VpiName());
                if (!live.count(n) && !in_loop_of(n)) live.insert(n);
            }
            void enterRef_obj(const UHDM::ref_obj* const r) override { see(r); }
            void enterRef_var(const UHDM::ref_var* const r) override { see(r); }
        };
        ReadFinder f;
        confine_listener_to_def(f, uhdm_design, owner);
        // The instances below the module are modules of their own: a read
        // there is not a read of this module's variable, and walking them
        // made every scan of an elaborated instance a scan of its whole
        // subtree (most of read_uhdm's time on Earlgrey).
        confine_listener_to_scope(f, owner);
        f.listenAny(owner);
        live = loop_var_live_.emplace(owner, std::move(f.live)).first;
    }
    bool dead = !live->second.count(name);
    loop_var_dead_cache_[key] = dead;
    if (dead && module) dead_loop_vars_[module].insert(name);
    if (dead && mode_debug)
        log("  loop variable '%s' is never read after its loops: not assigned\n", name.c_str());
    return dead;
}

// Whether `e` references a VARIABLE that has no module wire and is not a
// substituted loop value -- a `for (integer i ...)` loop variable seen before
// its loop is unrolled.  Importing such a reference creates a 32-bit module
// wire for it, so a const-ness probe must not (issue #1742).
bool UhdmImporter::index_refs_unmaterialised_var(const UHDM::any* e) {
    if (!e) return false;
    if (e->VpiType() == vpiOperation) {
        auto op = any_cast<const operation*>(e);
        if (op->Operands())
            for (auto o : *op->Operands())
                if (index_refs_unmaterialised_var(o)) return true;
        return false;
    }
    auto r = dynamic_cast<const ref_obj*>(e);
    if (!r) return false;
    std::string nm = std::string(r->VpiName());
    if (nm.empty() || loop_values.count(nm)) return false;
    if (!dynamic_cast<const UHDM::variables*>(r->Actual_group())) return false;
    return !find_wire_in_scope(nm) && !module->wire(RTLIL::escape_id(nm));
}

// True when every non-constant leaf of `e` is a variable of an enclosing for
// loop being scanned (scan_loop_vars_) or a parameter -- i.e. the index is a
// constant in every unrolled iteration.
bool UhdmImporter::index_is_loop_constant(const UHDM::any* e) {
    if (!e) return false;
    switch (e->VpiType()) {
        case vpiConstant: return true;
        case vpiRefObj:
        case vpiRefVar: {
            std::string nm = std::string(e->VpiName());
            if (scan_loop_vars_.count(nm)) return true;
            if (auto ro = dynamic_cast<const UHDM::ref_obj*>(e))
                if (auto act = ro->Actual_group())
                    if (act->UhdmType() == UHDM::uhdmparameter) return true;
            return false;
        }
        case vpiOperation: {
            auto op = any_cast<const UHDM::operation*>(e);
            if (!op || !op->Operands()) return false;
            bool saw_loop_var = false;
            for (auto o : *op->Operands()) {
                if (!index_is_loop_constant(o)) return false;
                if (o->VpiType() == vpiRefObj || o->VpiType() == vpiRefVar)
                    if (scan_loop_vars_.count(std::string(o->VpiName()))) saw_loop_var = true;
                if (o->VpiType() == vpiOperation) saw_loop_var = true;  // nested, already vetted
            }
            return saw_loop_var;
        }
        default: return false;
    }
}

// The REAL wire name of an assigned-signal entry: a target declared inside a
// generate scope (`gen_p.vd`) is a module wire under its scoped name, while
// the UHDM select still carries the bare `vd`.  The plain-ref branch of
// extract_assigned_signals resolves that; the bit-/part-/indexed-part-select
// branches did not, so a comb block's `vd = vq; … vd[8 +: 8] = v_i;` inside
// a generate `if` registered `gen_p.vd` (whole) AND `vd` (part), the whole-
// write prune never matched them, and the part write got its own ranged
// `$0\gen_p.vd[15:8]` temp with a self-hold default next to the full
// `$0\gen_p.vd` -- two STa updates on the same bits, the clear never reached
// the slice (snitch spatz_vfu's ipu_result_valid_d stayed 0, 170 co-simulated
// divergences).
std::string UhdmImporter::scoped_assigned_name(const std::string& nm) {
    if (nm.empty() || gen_scope_stack.empty()) return nm;
    if (module->wire(RTLIL::escape_id(nm))) return nm;
    if (RTLIL::Wire* sw = scoped_wire(nm)) return RTLIL::unescape_id(sw->name);
    return nm;
}

void UhdmImporter::extract_assigned_signals(const any* stmt, std::vector<AssignedSignal>& signals) {
    if (!stmt) return;

    switch (stmt->VpiType()) {
        case vpiAssignment:
        case vpiAssignStmt: {
            // `assignment` (x = y) and `assign_stmt` (`assign x = y` in a
            // task/func body — TaskOutputArgument) are distinct UHDM classes
            // both reached by vpiAssignStmt; cast generically (the old single
            // cast to `assignment` returned null for assign_stmt -> crash when
            // the task-body recursion below dereferenced it).
            const UHDM::expr* a_lhs = nullptr;
            // A VHDL impure function called on the RHS may assign the
            // process's variables (generate_function_process writes them
            // back): they need a `$0\` temp like any other target.
            if (auto assign = any_cast<const assignment*>(stmt)) {
                if (assign->Rhs() && is_vhdl_source(stmt)) {
                    std::set<std::string> ow;
                    vhdl_calls_outer_vars_written(assign->Rhs(), ow);
                    for (auto& n : ow)
                        if (name_map.count(n)) {
                            AssignedSignal os;
                            os.name = n;
                            os.lhs_expr = nullptr;
                            os.is_part_select = false;
                            signals.push_back(os);
                        }
                }
            }
            if (auto assign = any_cast<const assignment*>(stmt))
                a_lhs = assign->Lhs();
            else if (auto as = any_cast<const UHDM::assign_stmt*>(stmt))
                a_lhs = as->Lhs();
            if (auto lhs = a_lhs) {
                if (auto lhs_expr = dynamic_cast<const expr*>(lhs)) {
                    AssignedSignal sig;
                    sig.lhs_expr = lhs_expr;

                    log("extract_assigned_signals: LHS type is %d\n", lhs_expr->VpiType());
                    if (lhs_expr->VpiType() == vpiOperation) {
                        // Concat LHS — delegate to extract_lhs_signals which
                        // recurses on each operand (`{a, b[hi:lo]} <= rhs`).
                        extract_lhs_signals(lhs_expr, signals);
                    } else if (lhs_expr->VpiType() == vpiRefObj) {
                        auto ref = any_cast<const ref_obj*>(lhs_expr);
                        std::string nm = std::string(ref->VpiName());
                        // Whole-array write to an UNPACKED array (`arr <=
                        // '{default:'0}`): `arr` is not a wire — it was
                        // materialised as per-element registers \arr[0..N-1].
                        // Expand to per-element so the async-ff temp-wire path
                        // finds them (tcb_dev_gpio_cdc; else "Signal arr not
                        // found in module").  lhs_expr stays the whole-array LHS.
                        // Inside a generate scope the flat wire of a
                        // whole-accessed array declared there is
                        // `<scope>.<name>` (module.cpp's gen-scope flat
                        // path).  The bare lookup misses it, and the
                        // per-element expansion below probes BARE element
                        // names too, so it registered NOTHING: no temp, no
                        // sync update, and the NBA landed on the raw wire in
                        // the root case -- RSD BlockMultiPortRAM's
                        // `raReg <= ra` (WRITE_NUM > 1 arm) became a
                        // combinational assign, one cycle early.
                        RTLIL::Wire* scoped_flat = nullptr;
                        if (!module->wire(RTLIL::escape_id(nm)) && !gen_scope_stack.empty())
                            scoped_flat = scoped_wire(nm);
                        if (scoped_flat) {
                            sig.name = RTLIL::unescape_id(scoped_flat->name);
                            sig.is_part_select = false;
                            signals.push_back(sig);
                        } else if (int alow; !module->wire(RTLIL::escape_id(nm)) &&
                            (alow = expanded_array_low(nm)) >= 0) {
                            for (int i = alow; module->wire(RTLIL::escape_id(
                                     nm + "[" + std::to_string(i) + "]")); i++) {
                                AssignedSignal es;
                                es.name = nm + "[" + std::to_string(i) + "]";
                                es.lhs_expr = lhs_expr;
                                es.is_part_select = false;
                                signals.push_back(es);
                            }
                            log("extract_assigned_signals: expanded whole unpacked "
                                "array '%s' to per-element\n", nm.c_str());
                        } else {
                            sig.name = nm;
                            sig.is_part_select = false;
                            signals.push_back(sig);
                            log("extract_assigned_signals: Found assignment to '%s' (ref_obj)\n", ref->VpiName().data());
                        }
                    } else if (lhs_expr->VpiType() == vpiNetBit) {
                        auto net_bit = any_cast<const UHDM::net_bit*>(lhs_expr);
                        sig.name = std::string(net_bit->VpiName());
                        sig.is_part_select = false;
                        signals.push_back(sig);
                        log("extract_assigned_signals: Found assignment to '%s' (net_bit)\n", net_bit->VpiName().data());
                    } else if (lhs_expr->VpiType() == vpiIndexedPartSelect) {
                        // Handle indexed part selects like result[i*8 +: 8]
                        auto indexed_part_sel = any_cast<const indexed_part_select*>(lhs_expr);
                        sig.is_part_select = true;

                        // Get the signal name
                        if (!indexed_part_sel->VpiName().empty()) {
                            sig.name = std::string(indexed_part_sel->VpiName());
                        }

                        // A DYNAMIC-offset write (`dword[8*sel +: 8] <= v`) is
                        // lowered to per-element writes over the FULL base wire
                        // (emit_dynamic_indexed_part_select_write), so the base
                        // needs a full-width `$0\<base>` temp with a self-hold
                        // default — else a conditional (`if (st) …`) leaves the
                        // else-branch at X and the latch a comb block should
                        // infer is lost (latch_002).  Null lhs_expr makes the
                        // temp-wire pre-pass size the temp to the full base wire
                        // (same as vpiFor dynamic-index writes).  A constant
                        // offset keeps the per-slice temp (static path).
                        // A runtime / unsubstituted-loop-var offset is not a
                        // compile-time constant here; don't IMPORT it merely to
                        // test const-ness (that fabricates an undriven loop-var
                        // wire — the ibex_alu g_alu_rvb `.b`/`.h` residual).  The
                        // dyn_off verdict is unchanged (such offsets were already
                        // non-const -> dyn_off stays true).
                        bool dyn_off = true;
                        if (auto be = indexed_part_sel->Base_expr()) {
                            if (!offset_is_dynamic(be)) {
                                RTLIL::SigSpec o = import_expression(be);
                                if (o.is_fully_const()) dyn_off = false;
                            }
                        }
                        if (dyn_off) sig.lhs_expr = nullptr;

                        sig.name = scoped_assigned_name(sig.name);
                        signals.push_back(sig);
                        log("extract_assigned_signals: Found assignment to indexed part select of '%s'\n", sig.name.c_str());
                    } else if (lhs_expr->VpiType() == vpiPartSelect) {
                        // Handle part selects like result[7:0]
                        auto part_sel = any_cast<const part_select*>(lhs_expr);
                        sig.is_part_select = true;

                        if (auto parent = part_sel->VpiParent()) {
                            if (parent->VpiType() == vpiRefObj) {
                                auto ref = any_cast<const ref_obj*>(parent);
                                sig.name = std::string(ref->VpiName());
                            } else if (!parent->VpiName().empty()) {
                                sig.name = std::string(parent->VpiName());
                            }
                        }
                        // Fallback: get name directly from part_select if parent didn't provide it
                        if (sig.name.empty() && !part_sel->VpiDefName().empty()) {
                            sig.name = std::string(part_sel->VpiDefName());
                        }
                        if (sig.name.empty() && !part_sel->VpiName().empty()) {
                            sig.name = std::string(part_sel->VpiName());
                        }

                        // Element-array part-select (`mem[hi:lo] <= ...` where
                        // `mem` is an UNPACKED array split into per-element wires
                        // \mem[0]..\mem[N-1]): register EACH selected element as
                        // its own full-wire signal, so the always_ff lowering
                        // gives each its own $0\ temp + sync update — the
                        // import_part_select concat then remaps element-wise
                        // (MemorySlice's shift `mem[N-1:1] <= mem[N-2:0]`).
                        bool elem_array_handled = false;
                        if (!sig.name.empty() &&
                            expanded_array_low(sig.name) >= 0) {
                            int el = -1, er = -1;
                            if (auto le = part_sel->Left_range()) {
                                RTLIL::SigSpec s = import_expression(le);
                                if (s.is_fully_const()) el = s.as_const().as_int();
                            }
                            if (auto re = part_sel->Right_range()) {
                                RTLIL::SigSpec s = import_expression(re);
                                if (s.is_fully_const()) er = s.as_const().as_int();
                            }
                            // A range bound that's a module-parameter expression
                            // (`arr[CDC-1:1]`, CDC a param) doesn't const-fold in
                            // this context.  CDC-1 is the array's TOP index, so
                            // fall back to the element-wire count for an
                            // unresolved bound (tcb_dev_gpio_cdc's shift).
                            if (el < 0 || er < 0) {
                                int n = 0;
                                while (module->wire(RTLIL::escape_id(
                                           sig.name + "[" + std::to_string(n) + "]"))) n++;
                                if (n > 0) {
                                    if (el < 0) el = n - 1;
                                    if (er < 0) er = n - 1;
                                }
                            }
                            if (el >= 0 && er >= 0) {
                                int lo = std::min(el, er), hi = std::max(el, er);
                                for (int i = lo; i <= hi; i++) {
                                    std::string en = sig.name + "[" + std::to_string(i) + "]";
                                    if (name_map.count(en) ||
                                        module->wire(RTLIL::escape_id(en))) {
                                        AssignedSignal es;
                                        es.name = en;
                                        es.is_part_select = false;
                                        es.lhs_expr = nullptr;
                                        signals.push_back(es);
                                    }
                                }
                                elem_array_handled = true;
                                log("extract_assigned_signals: expanded element-array part-select '%s[%d:%d]'\n",
                                    sig.name.c_str(), el, er);
                            }
                        }
                        if (!elem_array_handled) {
                            sig.name = scoped_assigned_name(sig.name);
                            signals.push_back(sig);
                            log("extract_assigned_signals: Found assignment to part select of '%s'\n", sig.name.c_str());
                        }
                    } else if (lhs_expr->VpiType() == vpiBitSelect) {
                        // Handle bit selects like result[0] or memory[addr]
                        auto bit_sel = any_cast<const bit_select*>(lhs_expr);
                        sig.is_part_select = true;

                        // First try to get name from bit_select itself
                        if (!bit_sel->VpiName().empty()) {
                            sig.name = std::string(bit_sel->VpiName());
                        } else if (auto parent = bit_sel->VpiParent()) {
                            // Fall back to parent if bit_select doesn't have a name
                            if (parent->VpiType() == vpiRefObj) {
                                auto ref = any_cast<const ref_obj*>(parent);
                                sig.name = std::string(ref->VpiName());
                            } else if (!parent->VpiName().empty()) {
                                sig.name = std::string(parent->VpiName());
                            }
                        }

                        // Dynamic write to an expanded array (individual element wires exist,
                        // not a $memory object) with a non-constant index is handled specially
                        // in import_assignment_comb using per-element mux logic.
                        // Skip it here so we don't create a temp wire for the whole array.
                        if (!sig.name.empty()) {
                            auto idx = bit_sel->VpiIndex();
                            // Resolve the index rather than testing the raw node
                            // type: a genvar / gen-scope index (`arr[i]` in a
                            // genvar-unrolled always_ff) is a ref_obj, not a
                            // vpiConstant, yet folds to a constant element.
                            // Treating it as a dynamic write would skip the
                            // element entirely, so the FF is never created and
                            // the register collapses to combinational logic
                            // (Ibex ibex_id_stage `for (genvar i) imd_val_q[i]
                            // <= '0` — imd_val_q lost its flop).
                            RTLIL::SigSpec is;
                            bool is_const_idx = false;
                            if (idx) {
                                if (auto e = dynamic_cast<const expr*>(idx)) {
                                    // Don't import an unsubstituted for-loop-var
                                    // index (`sel[b*2+0]` before unrolling) just
                                    // to test const-ness — it fabricates an
                                    // undriven `b` wire (the g_alu_rvb `.b`/`.h`
                                    // residual).  A genvar already in loop_values
                                    // (imd_val_q) or a parameter still folds.
                                    if (!offset_is_dynamic(idx)) {
                                        is = import_expression(e);
                                        is_const_idx = is.is_fully_const();
                                    }
                                }
                            }
                            if (!is_const_idx) {
                                RTLIL::IdString mem_id = uid(RTLIL::escape_id(sig.name));
                                // Indexed by an enclosing for loop's variable
                                // (`p_reg[j] <= p_reg[j-1]`): the loop is
                                // unrolled, so each iteration writes ONE element
                                // at a constant index -- but which elements is
                                // unknowable here, so register them ALL.  Skipped
                                // as "dynamic", no element had a `$0\` temp and
                                // the unrolled writes landed in the case tree as
                                // combinational assignments: the shift register's
                                // upper stages lost their flops
                                // (forloop_desc_array_shift, verilog-ethernet
                                // axis_srl_fifo once the array was per-element).
                                if (!module->memories.count(mem_id) &&
                                    expanded_array_low(sig.name) >= 0 && idx &&
                                    index_is_loop_constant(idx)) {
                                    int low = expanded_array_low(sig.name);
                                    // Walk the elements under their REAL base
                                    // (scoped inside a generate block).
                                    std::string ab = expanded_array_base(sig.name);
                                    if (ab.empty()) ab = sig.name;
                                    int n = 0;
                                    while (module->wire(RTLIL::escape_id(
                                               ab + "[" + std::to_string(low + n) + "]")))
                                        n++;
                                    log("extract_assigned_signals: loop-indexed write to expanded array '%s' -> all %d elements\n",
                                        ab.c_str(), n);
                                    for (int k = low; k < low + n; k++) {
                                        AssignedSignal es = sig;
                                        es.name = ab + "[" + std::to_string(k) + "]";
                                        es.is_part_select = false;
                                        es.lhs_expr = nullptr;
                                        bool dup = false;
                                        for (auto& ex : signals) if (ex.name == es.name) { dup = true; break; }
                                        if (!dup) signals.push_back(es);
                                    }
                                    break;
                                }
                                if (!module->memories.count(mem_id) &&
                                    expanded_array_low(sig.name) >= 0) {
                                    // Remember the array: a constant-index
                                    // FIELD write to one of its elements must
                                    // not get its own ranged temp, or that
                                    // element ends up double-driven (see
                                    // dyn_elem_write_arrays).
                                    dyn_elem_write_arrays.insert(sig.name);
                                    dyn_expanded_skipped_.insert(sig.name);
                                    log("extract_assigned_signals: Skipping dynamic write to expanded array '%s'\n",
                                        sig.name.c_str());
                                    break;
                                }
                                // A dynamic row write into a PACKED array: one
                                // flat wire, no element wires, no `$mem`
                                // (`logic [P.RAS_SIZE-1:0][P.XLEN-1:0] memory;
                                // memory[Ptr] <= PCLinkE`, CORE-V Wally's
                                // RASPredictor).  With the LHS expression kept,
                                // the FF temp was built from the READ of that
                                // select -- the 64-bit `$shiftx` output wire --
                                // so the sync rule updated the aux wire and
                                // `memory` was never driven at all: 1024
                                // undriven bits and `RASPCF` stuck at 0.  Null
                                // it: the temp is then the full base wire, which
                                // is what emit_dynamic_packed_select_write
                                // writes into.
                                if (!module->memories.count(mem_id) &&
                                    module->wire(RTLIL::escape_id(sig.name))) {
                                    sig.lhs_expr = nullptr;
                                    sig.is_part_select = false;
                                }
                            } else if (expanded_array_low(sig.name) >= 0) {
                                // Constant/genvar bit-select of an UNPACKED array
                                // (`arr[0] <= ...`): the element is its OWN wire
                                // \arr[0] — name the signal after it (a full wire),
                                // not `\arr` which isn't a wire and trips "Signal
                                // arr not found" (tcb_dev_gpio_cdc).
                                sig.name += "[" + std::to_string(is.as_const().as_int()) + "]";
                                sig.is_part_select = false;
                            }
                        }

                        sig.name = scoped_assigned_name(sig.name);
                        signals.push_back(sig);
                        log("extract_assigned_signals: Found assignment to bit select of '%s'\n", sig.name.c_str());
                    } else if (lhs_expr->VpiType() == vpiVarSelect) {
                        // Multi-index element write on a flattened array
                        // (`my_array[i][j] <= …` on `logic m [1:0][5:0]`).  Report
                        // the BASE wire as a PARTIAL write so the always_ff
                        // lowering allocates one `$0\<base>` temp and a sync
                        // update, and map_to_temp_wire remaps the per-bit write to
                        // it.  Without this the multi-index write stayed
                        // combinational in root_case with an EMPTY sync — the
                        // register was lost entirely (check_mem/power_of_two).
                        auto vsel = any_cast<const var_select*>(lhs_expr);
                        std::string nm = std::string(vsel->VpiName());
                        // A per-element-wire array (\arr[0]..) isn't covered by a
                        // single base temp; leave those to the dynamic-write path.
                        // ...and that includes an array that ALSO has a flat
                        // whole-array wire: passing it whole to a child
                        // (`.r_i(reg_state)`, OpenTitan i3c_target_fsm) makes
                        // `\reg_state` exist as an ALIAS assembled from the
                        // element wires, and registering the write against it
                        // left the per-element writes of the same block with no
                        // `$0\` temps -- the async-reset always_ff came out with
                        // NO sync rule at all, so reg_state behaved as
                        // combinational logic and dropped every write the next
                        // cycle (190 diverging co-simulated cycles, read_slang
                        // clean).  The element branches below handle it.
                        // Only when the flat wire is that assembled ALIAS
                        // (`connect \reg_state {\reg_state[6] .. [0]}`): when
                        // it is the storage and the element wires are its
                        // slices (`connect \mem[23] \mem [759:728]`, sv-tests
                        // multi_dim_array_addressing_sim) the base is the right
                        // target.
                        // The flat wire is the STORAGE when an element wire is
                        // connected to a slice of it; otherwise (an alias
                        // assembled later from the elements) the element
                        // branches below own the write.
                        auto flat_is_storage = [&](const std::string& base) {
                            RTLIL::Wire* bw = module->wire(RTLIL::escape_id(base));
                            if (!bw) return false;
                            int low = expanded_array_low(base);
                            if (low < 0) return true;   // no element wires at all
                            RTLIL::Wire* ew = module->wire(RTLIL::escape_id(
                                base + "[" + std::to_string(low) + "]"));
                            if (!ew) return true;
                            for (auto& conn : module->connections())
                                if (conn.first.is_wire() && conn.first.as_wire() == ew &&
                                    conn.second.size() > 0 &&
                                    conn.second[0].wire == bw)
                                    return true;
                            return false;
                        };
                        if (!nm.empty() && module->wire(RTLIL::escape_id(nm)) &&
                            flat_is_storage(nm)) {
                            sig.name = nm;
                            sig.is_part_select = true;
                            // A DYNAMIC index (`m[i][sel] = d`): the target is
                            // the whole base.  Kept as a part select, the comb
                            // lowering imported the select to name its temp --
                            // the $shiftx READ -- and registered that read's
                            // output, which the read cell then also drove.
                            if (vsel->Exprs())
                                for (auto ix : *vsel->Exprs())
                                    if (ix->VpiType() != vpiPartSelect &&
                                        ix->VpiType() != vpiIndexedPartSelect &&
                                        offset_is_dynamic(ix)) {
                                        sig.lhs_expr = nullptr;
                                        sig.is_part_select = false;
                                        break;
                                    }
                            signals.push_back(sig);
                            log("extract_assigned_signals: Found assignment to var select of '%s'\n", nm.c_str());
                        } else if (!nm.empty() && vsel->Exprs() && !vsel->Exprs()->empty() &&
                                   expanded_array_low(nm) >= 0 &&
                                   offset_is_dynamic((*vsel->Exprs())[0]) &&
                                   index_is_loop_constant((*vsel->Exprs())[0])) {
                            // A LOOP-INDEXED first index on a per-element-wire
                            // array with a further select (`mem[k][l] = d[l]`
                            // under `for (k) for (l)`): the loop is unrolled,
                            // so every copy writes ONE element at a constant
                            // index -- which elements is unknowable here, so
                            // register them ALL, exactly as the bit-select
                            // branch does for `arr[k] = v`.  Reporting nothing
                            // left every element without a `$0\` temp and
                            // hold default: the unrolled byte writes landed on
                            // the element wires straight from the case tree,
                            // so an `always_latch` over them inferred NO latch
                            // (0 `$dlatch` where read_slang has 1024) and the
                            // PULP latch_scm register_file_1w_multi_port_read_be
                            // held every word only while its gated clock was
                            // high (pulpissimo + snitch, formal `differs`).
                            int low = expanded_array_low(nm);
                            std::string ab = expanded_array_base(nm);
                            if (ab.empty()) ab = nm;
                            int n = 0;
                            while (module->wire(RTLIL::escape_id(
                                       ab + "[" + std::to_string(low + n) + "]")))
                                n++;
                            log("extract_assigned_signals: loop-indexed var select write to expanded array '%s' -> all %d elements\n",
                                ab.c_str(), n);
                            for (int k = low; k < low + n; k++) {
                                AssignedSignal es = sig;
                                es.name = ab + "[" + std::to_string(k) + "]";
                                es.is_part_select = false;
                                es.lhs_expr = nullptr;
                                bool dup = false;
                                for (auto& ex : signals) if (ex.name == es.name) { dup = true; break; }
                                if (!dup) signals.push_back(es);
                            }
                        } else if (!nm.empty() && vsel->Exprs() && !vsel->Exprs()->empty() &&
                                   expanded_array_low(nm) >= 0) {
                            // ...except a CONSTANT first index on a per-element-wire
                            // array (`q[0][i*39+:39] <= ...`, OpenTitan
                            // acc_alu_bignum's `kmac_msg_intg_q [Share]` word
                            // registers): the target is the element wire \q[0].
                            // Reporting nothing left the write with no temp and
                            // no sync update — the assignment drove the element
                            // wire directly from the always_ff body, so the
                            // register was lost (and the element aliasing broke).
                            const any* i0 = (*vsel->Exprs())[0];
                            RTLIL::SigSpec is0;
                            if (auto ie = dynamic_cast<const expr*>(i0))
                                is0 = import_expression(ie);
                            if (is0.is_fully_const() && is0.size() > 0) {
                                std::string en = nm + "[" + std::to_string(is0.as_const().as_int()) + "]";
                                if (module->wire(RTLIL::escape_id(en)) || find_wire_in_scope(en)) {
                                    sig.name = en;
                                    sig.is_part_select = true;
                                    signals.push_back(sig);
                                    log("extract_assigned_signals: Found assignment to var select of element '%s'\n",
                                        en.c_str());
                                }
                            }
                        }
                    } else if (lhs_expr->VpiType() == vpiHierPath) {
                        // Two distinct shapes share this VPI type:
                        //   1. Struct-field write — `internal_bus.field`
                        //      where `internal_bus` is a wire of struct
                        //      type.  Report the BASE wire so the
                        //      always_ff/comb temp-wire setup creates a
                        //      single `$0\<base>` covering all fields;
                        //      the partial bit-slice gets remapped to a
                        //      slice of that temp wire later (see
                        //      import_assignment_comb).
                        //   2. Interface-port signal write —
                        //      `bus.rdt` where `bus` is a `.sub` modport
                        //      port.  `\bus` itself is NOT a wire;
                        //      `import_port` created `\bus.rdt` as a
                        //      module-local per-signal wire.  Report the
                        //      *full* hier_path so the temp-wire setup
                        //      allocates `$0\bus.rdt` and the sync rule
                        //      updates that wire (jeras/UHDM-tests/
                        //      tcb_gpio.sv).
                        // Distinguish by checking whether the base wire
                        // exists; if not, prefer the full path.
                        auto hp = any_cast<const hier_path*>(lhs_expr);
                        sig.is_part_select = false;
                        std::string full_name = std::string(hp->VpiName());
                        // Strip a trailing part-select whose index is an
                        // expression, `sub.req.wdt[i*8+:8]` — VpiName carries the
                        // raw `[i * 8+:8]` text (spaces/operators) which is not a
                        // legal RTLIL identifier, so escape_id() below would abort
                        // (degu SoC tcb register/logsize unrolled byte loops).
                        if (size_t br = full_name.find('['); br != std::string::npos) {
                            full_name = full_name.substr(0, br);
                            sig.is_part_select = true;
                            // The struct FIELD (`man.req.wdt`) is not itself a
                            // flattened wire — only the struct (`man.req`) is.
                            // Report the longest dotted prefix that IS a real
                            // (non-interface) wire so every byte-loop iteration
                            // shares one `$0\man.req` temp instead of colliding on
                            // the interface-port base `man`.
                            std::string cand = full_name;
                            while (true) {
                                RTLIL::Wire* w = module->wire(RTLIL::escape_id(cand));
                                if (w && !w->attributes.count(uid(
                                             RTLIL::escape_id("is_interface")))) {
                                    full_name = cand;
                                    break;
                                }
                                size_t d = cand.rfind('.');
                                if (d == std::string::npos) break;
                                cand = cand.substr(0, d);
                            }
                        }
                        std::string base;
                        size_t dot_pos = full_name.find('.');
                        if (dot_pos != std::string::npos)
                            base = full_name.substr(0, dot_pos);
                        else
                            base = full_name;
                        bool hp_expanded = false;
                        // Field write on a CONSTANT-indexed ELEMENT of a
                        // per-element unpacked array (`tl_h2d_int[0].a_valid =
                        // 1'b0`, tlul_lc_gate): the `[` strip above reduced the
                        // name to the ARRAY base, so the field write was booked
                        // against the flat base / a neighbouring element and
                        // got its own ranged temp — the process's whole-element
                        // write `tl_h2d_int[0] = tl_h2d_i` owned `$0\tl_h2d_int[0]`,
                        // the orphaned ranged temp became a latch and, through
                        // the whole-write alias, drove the INPUT port's a_valid
                        // (sram_ctrl: conflicting driver on ram_tl_i[108]).
                        // Name the element itself (a part of it is written).
                        bool hp_elem_named = false;
                        if (hp->Path_elems() && !hp->Path_elems()->empty() &&
                            (*hp->Path_elems())[0]->UhdmType() == uhdmbit_select) {
                            auto bs0 = any_cast<const bit_select*>((*hp->Path_elems())[0]);
                            // Probe only an index that cannot fabricate: importing a bare
                            // `for (integer i ...)` index here fabricated a
                            // module wire `\i`, which the unroller then drove
                            // with the loop's exit value in that arm only --
                            // a latch on a variable that does not outlive its
                            // loop (bsg_cache_miss, issue #1742).
                            if (bs0->VpiIndex() && !index_refs_unmaterialised_var(bs0->VpiIndex())) {
                                RTLIL::SigSpec is0 = import_expression(
                                    dynamic_cast<const UHDM::expr*>(bs0->VpiIndex()));
                                if (is0.size() > 0 && is0.is_fully_const()) {
                                    std::string en = base + "[" +
                                        std::to_string(is0.as_const().as_int()) + "]";
                                    if (module->wire(RTLIL::escape_id(en))) {
                                        sig.name = en;
                                        sig.is_part_select = true;
                                        hp_elem_named = true;
                                        log("extract_assigned_signals: hier_path element "
                                            "field write -> '%s' (partial)\n", en.c_str());
                                    }
                                }
                            }
                        }

                        // Interface ports have a 1-bit `\<port>`
                        // placeholder wire (set in `import_port` with
                        // the `is_interface` attribute) — that is NOT
                        // the real signal storage.  Skip it when
                        // deciding whether the base is a usable wire.
                        RTLIL::Wire* base_w = base.empty() ? nullptr :
                            module->wire(RTLIL::escape_id(base));
                        bool base_is_wire = base_w != nullptr &&
                            !base_w->attributes.count(uid(
                                RTLIL::escape_id("is_interface")));
                        bool full_is_wire = !full_name.empty() &&
                            module->wire(RTLIL::escape_id(full_name)) != nullptr;
                        // A trailing bit-select with a RUNTIME index
                        // (`map.a[adr]` — rp32 r5p_csr's union-member CSR
                        // write): importing the LHS expression READS it
                        // (the $shiftx aux), so the always_ff SSA path
                        // registered the aux instead of the base and the
                        // write became a combinational self-loop with an
                        // empty sync.  Force the full-wire temp (mark
                        // partial, drop the imported-LHS route).
                        if (hp->Path_elems() && !hp->Path_elems()->empty()) {
                            auto last_pe = hp->Path_elems()->back();
                            if (last_pe->UhdmType() == uhdmbit_select) {
                                auto lbs = any_cast<const bit_select*>(last_pe);
                                if (lbs->VpiIndex()) {
                                    RTLIL::SigSpec is;
                                    if (!index_refs_unmaterialised_var(lbs->VpiIndex()))
                                        is = import_expression(
                                            dynamic_cast<const UHDM::expr*>(lbs->VpiIndex()));
                                    if (is.size() == 0 || !is.is_fully_const()) {
                                        if (sig.lhs_expr) sig.loop_lhs_exprs.push_back(sig.lhs_expr);
                                        sig.lhs_expr = nullptr;
                                        sig.is_part_select = true;
                                    }
                                }
                            }
                            // The same for a RUNTIME index on the FIRST element
                            // (`ht_q[idx].tail <= nxt` on a packed array of
                            // structs, RSD Gshare phtQueue): importing the LHS
                            // read it through a fabricated import_hier_path aux,
                            // the always_ff registered the aux, the sync rule
                            // stayed empty, and the field write landed on the
                            // array wire as a combinational self-loop (issue
                            // #1778).  Register the whole base.
                            // Only a PACKED array (one wire): an UNPACKED one
                            // is per-element, its in-flight element temps are
                            // what the dynamic field write must update
                            // (mixed_array_elem_field_write_loop).
                            auto first_pe = hp->Path_elems()->front();
                            if (!hp_elem_named && first_pe != last_pe &&
                                first_pe->UhdmType() == uhdmbit_select &&
                                expanded_array_low(base) < 0) {
                                auto fbs = any_cast<const bit_select*>(first_pe);
                                if (fbs->VpiIndex()) {
                                    RTLIL::SigSpec is;
                                    if (!index_refs_unmaterialised_var(fbs->VpiIndex()))
                                        is = import_expression(
                                            dynamic_cast<const UHDM::expr*>(fbs->VpiIndex()));
                                    if (is.size() == 0 || !is.is_fully_const()) {
                                        if (sig.lhs_expr) sig.loop_lhs_exprs.push_back(sig.lhs_expr);
                                        sig.lhs_expr = nullptr;
                                        sig.is_part_select = true;
                                    }
                                }
                            }
                        }
                        if (hp_elem_named) {
                            // element name already chosen above
                        } else if (full_is_wire && !base_is_wire) {
                            sig.name = full_name;
                        } else if (base_is_wire) {
                            sig.name = base;
                        } else {
                            // Neither the full path (`sub.rsp.rdt`) nor the first
                            // component (`sub`, an interface-INSTANCE placeholder)
                            // is a real wire: this is a struct-field write on a
                            // flattened interface signal, whose wire is an interior
                            // prefix (`sub.rsp`) with the field a slice of it.  Find
                            // the longest dotted prefix that IS a real (non-
                            // interface) wire and mark it a part-select, so the
                            // always_ff temp-wire + sync-rule setup registers
                            // `$0\sub.rsp`.  Without this the register is tracked
                            // under `sub` (no such wire): no `$0\` temp, an EMPTY
                            // sync rule, and the registered read
                            // `sub.rsp.rdt <= mem[adr]` collapses to a combinational
                            // read — breaking DLY=1 pipelines (rp32 SoC
                            // r5p_soc_memory: the fetched instruction arrived one
                            // cycle early and never byte-aligned back to the CPU).
                            std::string chosen, probe = full_name;
                            while (!probe.empty()) {
                                RTLIL::Wire* w = module->wire(RTLIL::escape_id(probe));
                                if (w && !w->attributes.count(uid(
                                             RTLIL::escape_id("is_interface")))) {
                                    chosen = probe; break;
                                }
                                size_t d = probe.rfind('.');
                                if (d == std::string::npos) break;
                                probe = probe.substr(0, d);
                            }
                            if (!chosen.empty()) {
                                if (chosen.size() < full_name.size())
                                    sig.is_part_select = true;
                                sig.name = chosen;
                            } else {
                                // Per-element unpacked array (`bht_q[i][j] <= …`
                                // where `bht_q` was materialised as per-element
                                // wires \bht_q[0..N-1]): the base isn't a wire
                                // but its elements are.  Register each element so
                                // the async-ff temp-wire path finds them (CVA6
                                // bht.sv bht_q; else "Signal bht_q not found").
                                // Mirrors the whole-array ref_obj expansion above.
                                if (int blow; !module->wire(RTLIL::escape_id(base)) &&
                                    (blow = expanded_array_low(base)) >= 0) {
                                    for (int i = blow; module->wire(RTLIL::escape_id(
                                             base + "[" + std::to_string(i) + "]"));
                                         i++) {
                                        AssignedSignal es;
                                        es.name = base + "[" + std::to_string(i) + "]";
                                        // The ELEMENT wire, looked up by name.
                                        // Carrying the original `arr[idx].f`
                                        // expression re-imported it at temp
                                        // creation: a RUNTIME idx yields a read
                                        // mux wire, the temp was keyed to that,
                                        // no `$0\arr[k]` existed, and the write
                                        // landed on the register itself -- one
                                        // combinational loop per bit
                                        // (wireguard-fpga lkup_egress beat_buf:
                                        // 4881 loops in the SoC).
                                        es.lhs_expr = nullptr;
                                        es.is_part_select = false;
                                        signals.push_back(es);
                                    }
                                    log("extract_assigned_signals: expanded hier_path "
                                        "unpacked array '%s' to per-element\n",
                                        base.c_str());
                                    hp_expanded = true;
                                } else {
                                    sig.name = base;
                                }
                            }
                        }

                        if (!hp_expanded) {
                            signals.push_back(sig);
                            log("extract_assigned_signals: Found assignment to hier_path of '%s' (using '%s')\n",
                                full_name.c_str(), sig.name.c_str());
                        }
                    }
                }
            }
            break;
        }
        case vpiOperation: {
            // `x++` / `++x` / `x--` / `--x` as a STATEMENT writes its operand
            // (YosysHQ/yosys#2589: `always_ff @(posedge clk) seq++;`).  Without
            // this the operand got no $0\ temp and no sync rule: the increment
            // drove the register's own wire from an $add of itself -- a
            // combinational loop and no flop at all.
            auto op = any_cast<const operation*>(stmt);
            int ot = op ? op->VpiOpType() : 0;
            if ((ot == vpiPostIncOp || ot == vpiPreIncOp || ot == vpiPostDecOp || ot == vpiPreDecOp) &&
                op->Operands() && !op->Operands()->empty())
                if (auto operand = dynamic_cast<const expr*>((*op->Operands())[0]))
                    extract_lhs_signals(operand, signals);
            break;
        }
        case vpiBegin:
        case vpiNamedBegin: {
            UHDM::VectorOfany* stmts = begin_block_stmts(stmt);
            if (stmts) { 
                for (auto s : *stmts) {
                    extract_assigned_signals(s, signals);
                }
            }
            break;
        }
        // A while / do-while / repeat body writes signals like any other
        // statement.  Without these cases a variable written ONLY inside such
        // a loop got no `$0\` temp and no in-flight value: a do-while that
        // increments its own counter read the raw wire and looped (LRM
        // 12.7.5, test/lrm_do_while).
        case vpiWhile:
            if (auto ws = any_cast<const while_stmt*>(stmt))
                extract_assigned_signals(ws->VpiStmt(), signals);
            break;
        case vpiDoWhile:
            if (auto dw = any_cast<const UHDM::do_while*>(stmt))
                extract_assigned_signals(dw->VpiStmt(), signals);
            break;
        case vpiRepeat:
            if (auto rp = any_cast<const UHDM::repeat*>(stmt))
                extract_assigned_signals(rp->VpiStmt(), signals);
            break;
        case vpiCase: {
            auto case_st = any_cast<const UHDM::case_stmt*>(stmt);
            if (auto items = case_st->Case_items()) {
                for (auto item : *items) {
                    if (auto s = item->Stmt()) {
                        extract_assigned_signals(s, signals);
                    }
                }
            }
            break;
        }
        case vpiIf: {
            auto if_st = any_cast<const UHDM::if_stmt*>(stmt);
            if (auto then_stmt = if_st->VpiStmt()) {
                extract_assigned_signals(then_stmt, signals);
            }
            break;
        }
        case vpiIfElse: {
            auto if_else = any_cast<const UHDM::if_else*>(stmt);
            if (auto then_stmt = if_else->VpiStmt()) {
                extract_assigned_signals(then_stmt, signals);
            }
            if (auto else_stmt = if_else->VpiElseStmt()) {
                extract_assigned_signals(else_stmt, signals);
            }
            break;
        }
        case vpiFuncCall: {
            // A void FUNCTION called as a STATEMENT writes its output actuals
            // like a task does.  Only a SELECT actual is registered here --
            // `EmitInvalidOp(microOps[i])` in RSD Decoder's per-instruction
            // loops, whose element writes otherwise had no temp at all, so
            // the write-back landed on the raw wire and fought the sync
            // update of the one element a later plain assignment DID
            // register (microOps[1] of an illegal instruction lost its
            // envCode).  A WHOLE-signal actual is deliberately left alone:
            // the arms of a member write inside the body land on the formal's
            // own temp, and giving the actual a full-width temp of its own
            // strands them (test/tf_formal_member_write_in_branch).
            auto fc = any_cast<const UHDM::func_call*>(stmt);
            const UHDM::task_func* fdef = fc ? fc->Function() : nullptr;
            if (fc && fdef && fdef->Io_decls() && fc->Tf_call_args()) {
                auto io_decls = fdef->Io_decls();
                auto args = fc->Tf_call_args();
                size_t n = std::min(io_decls->size(), args->size());
                for (size_t i = 0; i < n; i++) {
                    auto io = any_cast<const UHDM::io_decl*>((*io_decls)[i]);
                    if (!io || io->VpiDirection() != vpiOutput) continue;
                    auto arg_expr = dynamic_cast<const UHDM::expr*>((*args)[i]);
                    if (!arg_expr) continue;
                    int at = arg_expr->VpiType();
                    if ((at != vpiBitSelect && at != vpiVarSelect &&
                         at != vpiPartSelect && at != vpiIndexedPartSelect) ||
                        arg_expr->VpiName().empty())
                        continue;
                    AssignedSignal sig;
                    sig.lhs_expr = arg_expr;
                    sig.is_part_select = true;
                    sig.name = std::string(arg_expr->VpiName());
                    signals.push_back(sig);
                }
            }
            break;
        }
        case vpiTaskCall: {
            // For task calls, we only extract:
            // 1. Output parameter targets (caller's arguments for output params)
            // 2. Module signals directly assigned by the task body
            // We do NOT extract task-internal variables (they are handled by task inlining)
            auto tc = any_cast<const UHDM::task_call*>(stmt);
            if (tc && tc->Task()) {
                auto task_def = tc->Task();
                auto io_decls = task_def->Io_decls();
                auto args = tc->Tf_call_args();

                // Collect task-local variable names to filter them out
                std::set<std::string> task_local_names;
                if (io_decls) {
                    for (auto io_any : *io_decls) {
                        auto io = any_cast<const UHDM::io_decl*>(io_any);
                        if (io) task_local_names.insert(std::string(io->VpiName()));
                    }
                }
                if (task_def->Variables()) {
                    for (auto var : *task_def->Variables()) {
                        task_local_names.insert(std::string(var->VpiName()));
                    }
                }

                // Extract output parameter targets from the call site
                if (io_decls && args) {
                    size_t n = std::min(io_decls->size(), args->size());
                    for (size_t i = 0; i < n; i++) {
                        auto io = any_cast<const UHDM::io_decl*>((*io_decls)[i]);
                        if (io && io->VpiDirection() == vpiOutput) {
                            auto arg = (*args)[i];
                            if (auto arg_expr = dynamic_cast<const UHDM::expr*>(arg)) {
                                AssignedSignal sig;
                                sig.lhs_expr = arg_expr;
                                sig.is_part_select = false;
                                if (arg_expr->VpiType() == vpiRefObj) {
                                    auto ref = any_cast<const UHDM::ref_obj*>(arg_expr);
                                    sig.name = std::string(ref->VpiName());
                                    signals.push_back(sig);
                                }
                            }
                        }
                    }
                }

                // Extract module signals assigned inside the task body
                // Only include signals that exist as module wires (skip task-internal variables)
                std::vector<AssignedSignal> task_body_signals;
                // A task that calls itself (VHDL `proc1(flag-1, ret)` in its
                // own body) is already being walked one level up, which
                // collects the same writes: entering it again recursed
                // until the stack overflowed.
                if (auto task_stmt = task_def->Stmt())
                    if (extract_tasks_open_.insert(task_def).second) {
                        extract_assigned_signals(task_stmt, task_body_signals);
                        extract_tasks_open_.erase(task_def);
                    }
                for (auto& sig : task_body_signals) {
                    if (!task_local_names.count(sig.name) && name_map.count(sig.name)) {
                        signals.push_back(sig);
                    }
                }
            }
            break;
        }
        case vpiFor: {
            // Extract signals assigned inside for loop body.
            // We cannot evaluate the (dynamic) loop index at this stage, so treat
            // any part-select assignment (e.g. q[k]) as a full-wire assignment by
            // returning is_part_select=false and lhs_expr=nullptr.  The caller will
            // create a full-width temp wire for the signal.
            const for_stmt* for_loop = any_cast<const for_stmt*>(stmt);
            // This loop's own variables: a select whose index mentions none
            // of them (only literals, parameters, genvars) writes the SAME
            // bits in every iteration and keeps its LHS node.
            std::set<std::string> own_lv;
            if (for_loop->VpiForInitStmts())
                for (auto s0 : *for_loop->VpiForInitStmts())
                    if (s0->VpiType() == vpiAssignment)
                        if (auto ia = any_cast<const assignment*>(s0); ia && ia->Lhs())
                            own_lv.insert(std::string(ia->Lhs()->VpiName()));
            std::function<bool(const UHDM::any*)> static_idx = [&](const UHDM::any* e) -> bool {
                if (!e) return false;
                if (e->VpiType() == vpiConstant) return true;
                if (e->VpiType() == vpiOperation) {
                    auto op = any_cast<const operation*>(e);
                    if (!op->Operands()) return false;
                    for (auto o : *op->Operands())
                        if (!static_idx(o)) return false;
                    return true;
                }
                if (auto r = dynamic_cast<const ref_obj*>(e)) {
                    if (own_lv.count(std::string(r->VpiName())) ||
                            scan_loop_vars_.count(std::string(r->VpiName())))
                        return false;
                    const UHDM::any* act = r->Actual_group();
                    return act && (act->UhdmType() == uhdmparameter ||
                                   act->UhdmType() == uhdmenum_const);
                }
                return false;
            };
            // `fault[c] = ...` with genvar `c` inside `for (int r ...)`
            // (ibex_pmp's access_fault): widening it to the whole wire made
            // every generated process copy and update ALL of `fault` -- one
            // driver per process on every bit (issue #1746).
            auto select_is_static = [&](const UHDM::any* l) -> bool {
                if (!l) return false;
                switch (l->VpiType()) {
                    case vpiBitSelect:
                        return static_idx(any_cast<const bit_select*>(l)->VpiIndex());
                    case vpiPartSelect: {
                        auto ps = any_cast<const part_select*>(l);
                        return static_idx(ps->Left_range()) && static_idx(ps->Right_range());
                    }
                    case vpiIndexedPartSelect: {
                        auto ip = any_cast<const indexed_part_select*>(l);
                        return static_idx(ip->Base_expr()) && static_idx(ip->Width_expr());
                    }
                    default:
                        return false;
                }
            };
            // Do two static selects name the same bits?
            auto same_static_select = [&](const UHDM::any* a, const UHDM::any* b) -> bool {
                if (a == b) return true;
                if (!a || !b || a->VpiType() != b->VpiType()) return false;
                switch (a->VpiType()) {
                    case vpiBitSelect:
                        return same_uhdm_expr(any_cast<const bit_select*>(a)->VpiIndex(),
                                              any_cast<const bit_select*>(b)->VpiIndex());
                    case vpiPartSelect: {
                        auto pa = any_cast<const part_select*>(a), pb = any_cast<const part_select*>(b);
                        return same_uhdm_expr(pa->Left_range(), pb->Left_range()) &&
                               same_uhdm_expr(pa->Right_range(), pb->Right_range());
                    }
                    case vpiIndexedPartSelect: {
                        auto ia = any_cast<const indexed_part_select*>(a), ib = any_cast<const indexed_part_select*>(b);
                        return ia->VpiIndexedPartSelectType() == ib->VpiIndexedPartSelectType() &&
                               same_uhdm_expr(ia->Base_expr(), ib->Base_expr()) &&
                               same_uhdm_expr(ia->Width_expr(), ib->Width_expr());
                    }
                    default:
                        return false;
                }
            };
            // Helper: dedup-add an AssignedSignal to `signals` (by name).
            auto dedup_add = [&](AssignedSignal sig) {
                // ANY select shape inside the loop body may be indexed by the
                // loop var — not just part-selects.  A bit/var-select
                // (`local_operands[i] = operands_i[i] >> ...`,
                // fpnew_opgroup_multifmt_slice's prepare_input) kept its LHS
                // node, the written-bits scan resolved it as element 0 (loop
                // unrolling hasn't run), and the STa update shrank to [15:0] —
                // the upper operand elements were computed into $0\ but never
                // driven out, so every non-zero lane operand read 0.
                if (select_is_static(sig.lhs_expr)) {
                    // same bits every iteration: keep the select
                } else if (sig.is_part_select ||
                    (sig.lhs_expr &&
                     (sig.lhs_expr->VpiType() == vpiBitSelect ||
                      sig.lhs_expr->VpiType() == vpiVarSelect ||
                      sig.lhs_expr->VpiType() == vpiIndexedPartSelect ||
                      sig.lhs_expr->VpiType() == vpiPartSelect))) {
                    if (sig.lhs_expr) sig.loop_lhs_exprs.push_back(sig.lhs_expr);
                    sig.is_part_select = false;
                    sig.lhs_expr = nullptr;
                }
                for (auto& existing : signals)
                    if (existing.name == sig.name) {
                        existing.loop_lhs_exprs.insert(existing.loop_lhs_exprs.end(),
                                                       sig.loop_lhs_exprs.begin(),
                                                       sig.loop_lhs_exprs.end());
                        // A loop-body write with UNKNOWABLE bits (indexed by
                        // the loop var — lhs_expr was nulled above) must widen
                        // the surviving entry to the FULL wire, or the
                        // written-bits scan misses the loop's bits and the
                        // STa update drops them (CVA6 cva6_ptw
                        // `shared_tlb_update_o.is_page[x][y]` after the
                        // top-level `.valid`/`.pad` field writes).
                        if (!sig.lhs_expr && existing.lhs_expr) {
                            existing.loop_lhs_exprs.push_back(existing.lhs_expr);
                            existing.is_part_select = false;
                            existing.lhs_expr = nullptr;
                        }
                        // Two static selects of DIFFERENT bits of one signal
                        // (`hdr[3:0] = ..; hdr[7:4] = ..;` in the body): one
                        // entry tracks only one of them, so the other's
                        // in-flight value was lost and a read later in the
                        // same iteration took the wire's FINAL value
                        // (verilog-pcie pcie_us_if_cc's seg_cc_hdr, #2085).
                        // Widen to the whole wire, as before #1746; the same
                        // select written twice (`fault[c]`) keeps it.
                        else if (sig.lhs_expr && existing.lhs_expr &&
                                 !same_static_select(sig.lhs_expr, existing.lhs_expr)) {
                            existing.loop_lhs_exprs.push_back(existing.lhs_expr);
                            existing.loop_lhs_exprs.push_back(sig.lhs_expr);
                            existing.is_part_select = false;
                            existing.lhs_expr = nullptr;
                        }
                        return;
                    }
                signals.push_back(sig);
            };
            // A LOCALLY-declared loop var (`for (int i = ...)`) is
            // loop_values-only and must NOT become a module wire — otherwise it
            // leaks as `assign i = 1'hx` (MultipleAssignments).  Detect it (init
            // LHS is a variable-declaration node, not a ref_obj/ref_var) so the
            // init/inc scan below can skip it.
            std::string local_loopvar;
            if (for_loop->VpiForInitStmts() && !for_loop->VpiForInitStmts()->empty()) {
                auto s0 = (*for_loop->VpiForInitStmts())[0];
                if (s0->VpiType() == vpiAssignment) {
                    auto ia0 = any_cast<const assignment*>(s0);
                    if (ia0->Lhs()) {
                        int lt = ia0->Lhs()->VpiType();
                        if (lt != vpiRefObj && lt != vpiRefVar &&
                            !ia0->Lhs()->VpiName().empty())
                            local_loopvar = std::string(ia0->Lhs()->VpiName());
                    }
                }
            }
            // Also scan the init and increment statements — for a
            // module-scope `integer k` used as the loop var
            // (`for (k=0; k<N; k=k+1)`), `k` is written by the init
            // `k=0` and the increment `k=k+1`.  Without this scan, no
            // `$0\k` temp wire is created and the post-loop value of
            // `k` (substituted into expressions like `y = k - ...`)
            // never gets driven onto the actual wire — yosys/tests/
            // simple/forloops.v depends on this.  (Skipped for a
            // locally-declared loop var per `local_loopvar` above.)
            // ... nor for a module-level variable whose post-loop value is
            // dead (loop_var_dead): it gets no `$0\` temp and no update.
            bool dead_loopvar = false;
            if (local_loopvar.empty() && for_loop->VpiForInitStmts() &&
                    !for_loop->VpiForInitStmts()->empty())
                if (auto ia0 = dynamic_cast<const assignment*>((*for_loop->VpiForInitStmts())[0]))
                    if (ia0->Lhs())
                        dead_loopvar = loop_var_dead(for_loop, std::string(ia0->Lhs()->VpiName()));
            if (for_loop->VpiForInitStmts() && local_loopvar.empty() && !dead_loopvar) {
                for (auto s : *for_loop->VpiForInitStmts()) {
                    std::vector<AssignedSignal> init_signals;
                    extract_assigned_signals(s, init_signals);
                    for (auto& sig : init_signals) dedup_add(sig);
                }
            }
            if (for_loop->VpiForIncStmts() && local_loopvar.empty() && !dead_loopvar) {
                for (auto s : *for_loop->VpiForIncStmts()) {
                    std::vector<AssignedSignal> inc_signals;
                    extract_assigned_signals(s, inc_signals);
                    for (auto& sig : inc_signals) dedup_add(sig);
                }
            }
            if (auto body = for_loop->VpiStmt()) {
                // The loop variable is a per-iteration constant for the body
                // scan (see the expanded-array element registration above).
                std::vector<std::string> added_lv;
                if (for_loop->VpiForInitStmts())
                    for (auto s0 : *for_loop->VpiForInitStmts()) {
                        if (s0->VpiType() != vpiAssignment) continue;
                        auto ia = any_cast<const assignment*>(s0);
                        if (!ia || !ia->Lhs()) continue;
                        std::string nm = std::string(ia->Lhs()->VpiName());
                        if (!nm.empty() && scan_loop_vars_.insert(nm).second) added_lv.push_back(nm);
                    }
                std::vector<AssignedSignal> body_signals;
                extract_assigned_signals(body, body_signals);
                for (auto& nm : added_lv) scan_loop_vars_.erase(nm);
                for (auto& sig : body_signals) dedup_add(sig);
            }
            break;
        }
        case vpiForeachStmt: {
            // `foreach (s.member[i]) s.member[i].f = ...` — the body's writes
            // are indexed by the loop var exactly like a vpiFor body, and the
            // caller's written-bits scan needs them: unscanned, the unrolled
            // writes land in the shared `$0\<base>` temp but their bits are
            // absent from the partial STa update, so they never leave the
            // process (Caliptra soc_ifc_top: 24 fuse `swwel` bits undriven,
            // `fuse_hek_seed` and `fuse_manuf_dbg_unlock_token`).
            auto fe = any_cast<const UHDM::foreach_stmt*>(stmt);
            if (fe && fe->VpiStmt()) {
                // The loop vars are per-iteration constants for the body scan,
                // as a for loop's are: without them `my_array[src] <= d` in an
                // always_ff was taken for a DYNAMIC element write, skipped by
                // the register scan, and never got a flop (YosysHQ/yosys#5878).
                std::vector<std::string> added_lv;
                if (fe->VpiLoopVars())
                    for (auto lv : *fe->VpiLoopVars()) {
                        if (!lv) continue;
                        std::string nm = std::string(lv->VpiName());
                        if (!nm.empty() && scan_loop_vars_.insert(nm).second) added_lv.push_back(nm);
                    }
                std::vector<AssignedSignal> body_signals;
                extract_assigned_signals(fe->VpiStmt(), body_signals);
                for (auto& nm : added_lv) scan_loop_vars_.erase(nm);
                for (auto& sig : body_signals) {
                    // Same normalisation the for-loop path applies: a
                    // loop-var-indexed LHS cannot be resolved here, so it is
                    // recorded as a bounded loop write of the base.
                    if (sig.is_part_select ||
                        (sig.lhs_expr &&
                         (sig.lhs_expr->VpiType() == vpiBitSelect ||
                          sig.lhs_expr->VpiType() == vpiVarSelect ||
                          sig.lhs_expr->VpiType() == vpiIndexedPartSelect ||
                          sig.lhs_expr->VpiType() == vpiPartSelect ||
                          sig.lhs_expr->VpiType() == vpiHierPath))) {
                        if (sig.lhs_expr) sig.loop_lhs_exprs.push_back(sig.lhs_expr);
                        sig.is_part_select = false;
                        sig.lhs_expr = nullptr;
                    }
                    bool merged = false;
                    for (auto& existing : signals)
                        if (existing.name == sig.name) {
                            existing.loop_lhs_exprs.insert(existing.loop_lhs_exprs.end(),
                                                           sig.loop_lhs_exprs.begin(),
                                                           sig.loop_lhs_exprs.end());
                            if (!sig.lhs_expr && existing.lhs_expr) {
                                existing.loop_lhs_exprs.push_back(existing.lhs_expr);
                                existing.is_part_select = false;
                                existing.lhs_expr = nullptr;
                            }
                            merged = true;
                            break;
                        }
                    if (!merged) signals.push_back(sig);
                }
            }
            break;
        }
    }
}


// Extract signal names from a UHDM process statement
bool UhdmImporter::extract_signal_names_from_process(const UHDM::any* stmt, 
                                                   std::string& output_signal, std::string& input_signal,
                                                   std::string& clock_signal, std::string& reset_signal,
                                                   std::vector<int>& slice_offsets, std::vector<int>& slice_widths) {
    
    uhdm_trace("UHDM: Extracting signal names from process statement\n");
    
    // Handle event_control wrapper (for always_ff @(...))
    if (stmt->VpiType() == vpiEventControl) {
        const UHDM::event_control* event_ctrl = any_cast<const UHDM::event_control*>(stmt);
        if (auto controlled_stmt = event_ctrl->Stmt()) {
            // Extract the actual statement from event control
            stmt = controlled_stmt;
            uhdm_trace("UHDM: Unwrapped event_control, found inner statement type: %s (vpiType=%d)\n", 
                UhdmName(stmt->UhdmType()).c_str(), stmt->VpiType());
        }
    }
    
    // Handle begin block
    VectorOfany* stmts = begin_block_stmts(stmt);
    if (stmts) {
        // Get first statement from begin block
        stmt = stmts->at(0);
        uhdm_trace("UHDM: Unwrapped begin block, found inner statement type: %s (vpiType=%d)\n",
            UhdmName(stmt->UhdmType()).c_str(), stmt->VpiType());
    }
    
    // For simple_counter, we need to extract from the if statement structure
    if (stmt->VpiType() == vpiIf || stmt->VpiType() == vpiIfElse) {
        uhdm_trace("UHDM: Found if statement, VpiType=%d, UhdmType=%s\n", stmt->VpiType(), UhdmName(stmt->UhdmType()).c_str());
        
        // Check if this is an if_else or just if_stmt
        if (stmt->UhdmType() == uhdmif_else) {
            const UHDM::if_else* if_else_stmt = any_cast<const UHDM::if_else*>(stmt);
            
            // For simple always_ff patterns like: if (!rst_n) count <= 0; else count <= count + 1;
            // We look for assignments in the then/else branches
            
            // Check then statement for reset assignment
            if (auto then_stmt = if_else_stmt->VpiStmt()) {
                uhdm_trace("UHDM: Then statement type: %s (vpiType=%d)\n", UhdmName(then_stmt->UhdmType()).c_str(), then_stmt->VpiType());
                // Handle begin blocks
                if (then_stmt->VpiType() == vpiBegin || then_stmt->VpiType() == vpiNamedBegin) {
                    VectorOfany* stmts = begin_block_stmts(then_stmt);
                    if (stmts) {
                        // Look for assignment inside begin block
                        for (auto stmt : *stmts) {
                            if (stmt->VpiType() == vpiAssignment) {
                                then_stmt = stmt;
                                break;
                            }
                        }
                    }
                }
                
                if (then_stmt->VpiType() == vpiAssignment) {
                    const UHDM::assignment* assign = any_cast<const UHDM::assignment*>(then_stmt);
                    if (auto lhs = assign->Lhs()) {
                        if (lhs->VpiType() == vpiRefObj) {
                            const UHDM::ref_obj* ref = any_cast<const UHDM::ref_obj*>(lhs);
                            output_signal = std::string(ref->VpiName());
                            uhdm_trace("UHDM: Found output signal from reset assignment: %s\n", output_signal.c_str());
                        } else if (lhs->VpiType() == vpiIndexedPartSelect) {
                            // For indexed part selects like result[i*8 +: 8], we need to extract the base signal
                            const UHDM::indexed_part_select* ips = any_cast<const UHDM::indexed_part_select*>(lhs);
                            // Try to get the base signal name
                            if (!ips->VpiDefName().empty()) {
                                output_signal = std::string(ips->VpiDefName());
                            } else if (!ips->VpiName().empty()) {
                                output_signal = std::string(ips->VpiName());
                            } else if (auto parent = ips->VpiParent()) {
                                if (!parent->VpiDefName().empty()) {
                                    output_signal = std::string(parent->VpiDefName());
                                } else if (!parent->VpiName().empty()) {
                                    output_signal = std::string(parent->VpiName());
                                }
                            }
                            uhdm_trace("UHDM: Found output signal from indexed part select: %s\n", output_signal.c_str());
                            
                            // Extract slice information from indexed part select
                            if (ips->Base_expr()) {
                                RTLIL::SigSpec base_expr = import_expression(ips->Base_expr());
                                if (base_expr.is_fully_const()) {
                                    int offset = base_expr.as_const().as_int();
                                    slice_offsets.push_back(offset);
                                    uhdm_trace("UHDM: Indexed part select offset: %d\n", offset);
                                }
                            }
                            if (ips->Width_expr()) {
                                RTLIL::SigSpec width_expr = import_expression(ips->Width_expr());
                                if (width_expr.is_fully_const()) {
                                    int width = width_expr.as_const().as_int();
                                    slice_widths.push_back(width);
                                    uhdm_trace("UHDM: Indexed part select width: %d\n", width);
                                }
                            }
                        }
                    }
                }
            }
            
            // Check else statement for normal assignment  
            if (auto else_stmt = if_else_stmt->VpiElseStmt()) {
                uhdm_trace("UHDM: Found else statement, type: %s (vpiType=%d)\n", 
                    UhdmName(else_stmt->UhdmType()).c_str(), else_stmt->VpiType());
                // Handle begin blocks
                if (else_stmt->VpiType() == vpiBegin || else_stmt->VpiType() == vpiNamedBegin) {
                    VectorOfany* stmts = begin_block_stmts(stmt);
                    if (stmts) {
                        // Look for assignment inside begin block
                        for (auto stmt : *stmts) {
                            if (stmt->VpiType() == vpiAssignment) {
                                else_stmt = stmt;
                                break;
                            }
                        }
                    }
                }
                
                if (else_stmt->VpiType() == vpiAssignment) {
                    const UHDM::assignment* assign = any_cast<const UHDM::assignment*>(else_stmt);
                    uhdm_trace("UHDM: Processing else assignment\n");
                    if (auto rhs = assign->Rhs()) {
                        uhdm_trace("UHDM: RHS type: %s (vpiType=%d)\n", UhdmName(rhs->UhdmType()).c_str(), rhs->VpiType());
                        // For simple ref like "unit_result"
                        if (rhs->VpiType() == vpiRefObj) {
                            const UHDM::ref_obj* ref = any_cast<const UHDM::ref_obj*>(rhs);
                            input_signal = std::string(ref->VpiName());
                            uhdm_trace("UHDM: Found input signal from else assignment: %s\n", input_signal.c_str());
                        }
                        // For expressions like "count + 1", we want to extract "count" as input
                        else if (rhs->VpiType() == vpiOperation) {
                            const UHDM::operation* op = any_cast<const UHDM::operation*>(rhs);
                            if (auto operands = op->Operands()) {
                                for (auto operand : *operands) {
                                    if (operand->VpiType() == vpiRefObj) {
                                        const UHDM::ref_obj* ref = any_cast<const UHDM::ref_obj*>(operand);
                                        input_signal = std::string(ref->VpiName());
                                        uhdm_trace("UHDM: Found input signal from operation: %s\n", input_signal.c_str());
                                        break;
                                    }
                                }
                            }
                        }
                    }
                } else if (else_stmt->VpiType() == vpiIfElse || else_stmt->VpiType() == vpiIf) {
                    // Handle else-if case
                    const UHDM::any* else_if_stmt = else_stmt;
                    if (else_if_stmt->UhdmType() == uhdmif_else) {
                        const UHDM::if_else* nested_if_else = any_cast<const UHDM::if_else*>(else_if_stmt);
                        // Check the then statement of the else-if
                        if (auto then_stmt = nested_if_else->VpiStmt()) {
                            if (then_stmt->VpiType() == vpiAssignment) {
                                const UHDM::assignment* assign = any_cast<const UHDM::assignment*>(then_stmt);
                                if (auto lhs = assign->Lhs()) {
                                    if (lhs->VpiType() == vpiRefObj) {
                                        const UHDM::ref_obj* ref = any_cast<const UHDM::ref_obj*>(lhs);
                                        // Only update output_signal if it's empty (priority to first-level assignment)
                                        if (output_signal.empty()) {
                                            output_signal = std::string(ref->VpiName());
                                            uhdm_trace("UHDM: Found output signal from else-if assignment: %s\n", output_signal.c_str());
                                        }
                                    }
                                }
                                if (auto rhs = assign->Rhs()) {
                                    if (rhs->VpiType() == vpiRefObj) {
                                        const UHDM::ref_obj* ref = any_cast<const UHDM::ref_obj*>(rhs);
                                        input_signal = std::string(ref->VpiName());
                                        uhdm_trace("UHDM: Found input signal from else-if assignment: %s\n", input_signal.c_str());
                                    }
                                }
                            }
                        }
                    } else if (else_if_stmt->VpiType() == vpiIf) {
                        const UHDM::if_stmt* nested_if = any_cast<const UHDM::if_stmt*>(else_if_stmt);
                        // Check the then statement of the else-if
                        if (auto then_stmt = nested_if->VpiStmt()) {
                            if (then_stmt->VpiType() == vpiAssignment) {
                                const UHDM::assignment* assign = any_cast<const UHDM::assignment*>(then_stmt);
                                if (auto lhs = assign->Lhs()) {
                                    if (lhs->VpiType() == vpiRefObj) {
                                        const UHDM::ref_obj* ref = any_cast<const UHDM::ref_obj*>(lhs);
                                        // Only update output_signal if it's empty (priority to first-level assignment)
                                        if (output_signal.empty()) {
                                            output_signal = std::string(ref->VpiName());
                                            uhdm_trace("UHDM: Found output signal from else-if assignment: %s\n", output_signal.c_str());
                                        }
                                    }
                                }
                                if (auto rhs = assign->Rhs()) {
                                    if (rhs->VpiType() == vpiRefObj) {
                                        const UHDM::ref_obj* ref = any_cast<const UHDM::ref_obj*>(rhs);
                                        input_signal = std::string(ref->VpiName());
                                        uhdm_trace("UHDM: Found input signal from else-if assignment: %s\n", input_signal.c_str());
                                    }
                                }
                            }
                        }
                    }
                }
            }
            
            // Extract reset signal from condition (!rst_n)
            if (auto condition = if_else_stmt->VpiCondition()) {
                if (condition->VpiType() == vpiOperation) {
                    const UHDM::operation* op = any_cast<const UHDM::operation*>(condition);
                    if (auto operands = op->Operands()) {
                        for (auto operand : *operands) {
                            if (operand->VpiType() == vpiRefObj) {
                                const UHDM::ref_obj* ref = any_cast<const UHDM::ref_obj*>(operand);
                                reset_signal = std::string(ref->VpiName());
                                uhdm_trace("UHDM: Found reset signal from condition: %s\n", reset_signal.c_str());
                                break;
                            }
                        }
                    }
                }
            }
        } else {
            // Handle simple if_stmt without else
            uhdm_trace("UHDM: Processing simple if_stmt (no else clause)\n");
        }
    }
    
    // For clock signal, we need to look at the sensitivity list (this is tricky in UHDM)
    // For now, use a common default
    clock_signal = "clk";  
    
    // For simple_counter, count is both input and output, so allow this case
    if (!output_signal.empty() && input_signal.empty()) {
        input_signal = output_signal;  // count is both input and output
    }
    
    // Return true if we found at least an output signal
    bool success = !output_signal.empty();
    uhdm_trace("UHDM: Signal extraction %s: output=%s, input=%s, clock=%s, reset=%s\n",
        success ? "succeeded" : "failed",
        output_signal.c_str(), input_signal.c_str(), 
        clock_signal.c_str(), reset_signal.c_str());
    
    return success;
}

// Check if a statement contains complex constructs (for loops, memory writes, etc.)
bool UhdmImporter::contains_complex_constructs(const any* stmt) {
    if (!stmt) return false;
    
    int stmt_type = stmt->VpiType();
    
    // Check for complex statement types
    if (stmt_type == vpiFor || stmt_type == vpiForever || stmt_type == vpiWhile) {
        return true;
    }

    // A write to a dynamic indexed part-select (`mem[idx +: W] <= data` with a
    // non-constant `idx`) needs the read-modify-write handling in
    // import_statement_sync; the simple-if optimisation imports the LHS as a
    // read and silently drops the write (memlib_wide_sdp's flat `reg [79:0]`).
    // Treat it as complex so this block falls through to the general path.
    if (stmt_type == vpiAssignment || stmt_type == vpiAssignStmt) {
        const assignment* a = any_cast<const assignment*>(stmt);
        if (a && a->Lhs() && a->Lhs()->VpiType() == vpiIndexedPartSelect) {
            auto ips = any_cast<const indexed_part_select*>(a->Lhs());
            if (ips && ips->Base_expr() &&
                ips->Base_expr()->VpiType() != vpiConstant)
                return true;
        }
        // Partial (byte-enable) memory write `mem[addr][hi:lo] <= data`, a
        // var_select LHS on a $memory.  The simple-if optimisation imports the
        // LHS as a read-modify and silently DROPS the write (WR_PORTS=0), so the
        // memory keeps its init and the write never lands — rp32's byte-enabled
        // SoC RAM `if (byt[i]) mem[a][8*i+:8] <= wdt[..]`.  Treat it as complex
        // so the block falls through to the general memory-write path, which
        // drives the per-bit write-enable slice via import_statement_comb.
        if (a && a->Lhs() && a->Lhs()->VpiType() == vpiVarSelect) {
            auto vs = any_cast<const var_select*>(a->Lhs());
            if (vs && module &&
                module->memories.count(resolve_mem_id(std::string(vs->VpiName()))))
                return true;
        }
    }

    // Note: whole-word memory writes (bit_select LHS, `mem[addr] <= data`) are
    // still allowed in simple if patterns; they are handled specially during
    // switch statement generation.  Only partial (var_select) writes fall out
    // above.
    
    // Check for begin blocks (both regular and named)
    if (stmt_type == vpiBegin || stmt_type == vpiNamedBegin) {
        VectorOfany* stmts = begin_block_stmts(stmt);
        if (stmts) {
            for (auto sub_stmt : *stmts) {
                if (sub_stmt && contains_complex_constructs(sub_stmt)) {
                    return true;
                }
            }
        }
    } else if (stmt_type == vpiIf) {
        // Check for nested if statements
        const UHDM::if_stmt* if_stmt = any_cast<const UHDM::if_stmt*>(stmt);
        if (if_stmt) {
            if (if_stmt->VpiStmt() && contains_complex_constructs(if_stmt->VpiStmt())) {
                return true;
            }
        }
    } else if (stmt_type == vpiIfElse) {
        // Check for nested if statements
        const if_else* if_stmt = any_cast<const if_else*>(stmt);
        if (if_stmt) {
            if (if_stmt->VpiStmt() && contains_complex_constructs(if_stmt->VpiStmt())) {
                return true;
            }
            if (if_stmt->VpiElseStmt() && contains_complex_constructs(if_stmt->VpiElseStmt())) {
                return true;
            }
        }
    }
    
    return false;
}

// Extract just the signal names from assignments
void UhdmImporter::extract_assigned_signal_names(const any* stmt, std::set<std::string>& signal_names) {
    std::vector<AssignedSignal> signals;
    extract_assigned_signals(stmt, signals);
    for (const auto& sig : signals) {
        if (!sig.name.empty()) {
            signal_names.insert(sig.name);
        }
    }
}

// Collect base names of signals written via BLOCKING (`=`) assignments
// only.  Used by emit_full_case_default in always_ff context: genrtlil
// emits `\sig = X` in a full_case default ONLY for blocking-assigned
// combinational temps (e.g. picorv32's set_mem_do_*/current_pc/
// next_irq_pending), while non-blocking (`<=`) FF signals must HOLD
// (an X on a FF's D collapses its whole cone to X — see commit ee63b3e4).
void UhdmImporter::collect_blocking_assigned_names(const any* stmt, std::set<std::string>& signal_names) {
    if (!stmt) return;
    switch (stmt->VpiType()) {
        case vpiAssignment:
        case vpiAssignStmt: {
            const assignment* assign = require_assignment(stmt, "collect_blocking_assigned_names");
            if (assign->VpiBlocking()) {
                std::vector<AssignedSignal> sigs;
                extract_assigned_signals(stmt, sigs);
                for (const auto& s : sigs)
                    if (!s.name.empty()) signal_names.insert(s.name);
            }
            break;
        }
        case vpiBegin:
        case vpiNamedBegin: {
            if (VectorOfany* stmts = begin_block_stmts(stmt))
                for (auto s : *stmts) collect_blocking_assigned_names(s, signal_names);
            break;
        }
        case vpiIf: {
            const UHDM::if_stmt* i = any_cast<const UHDM::if_stmt*>(stmt);
            collect_blocking_assigned_names(i->VpiStmt(), signal_names);
            break;
        }
        case vpiIfElse: {
            const if_else* i = any_cast<const if_else*>(stmt);
            collect_blocking_assigned_names(i->VpiStmt(), signal_names);
            collect_blocking_assigned_names(i->VpiElseStmt(), signal_names);
            break;
        }
        case vpiCase: {
            const case_stmt* c = any_cast<const case_stmt*>(stmt);
            if (c->Case_items())
                for (auto it : *c->Case_items())
                    collect_blocking_assigned_names(it->Stmt(), signal_names);
            break;
        }
        case vpiFor: {
            const for_stmt* f = any_cast<const for_stmt*>(stmt);
            collect_blocking_assigned_names(f->VpiStmt(), signal_names);
            break;
        }
        case vpiForeachStmt: {
            auto fe = any_cast<const UHDM::foreach_stmt*>(stmt);
            collect_blocking_assigned_names(fe->VpiStmt(), signal_names);
            break;
        }
        case vpiRepeat: {
            const UHDM::repeat* r = any_cast<const UHDM::repeat*>(stmt);
            collect_blocking_assigned_names(r->VpiStmt(), signal_names);
            break;
        }
    }
}

// Helper function to check if an assignment is a memory write
void UhdmImporter::stamp_mem_unpacked_dims(RTLIL::Memory* mem, const std::vector<int>& sizes,
                                           const std::vector<int>& los) {
    if (!mem || sizes.size() < 2) return;
    mem->attributes[uid("\\uhdm_unpacked_dims")] = RTLIL::Const((int)sizes.size());
    for (size_t k = 0; k < sizes.size(); k++) {
        mem->attributes[uid(RTLIL::escape_id(stringf("uhdm_dim_size_%d", (int)k)))] = RTLIL::Const(sizes[k]);
        mem->attributes[uid(RTLIL::escape_id(stringf("uhdm_dim_lo_%d", (int)k)))] = RTLIL::Const(los[k]);
    }
}

int UhdmImporter::mem_unpacked_dims(const RTLIL::Memory* mem) {
    if (!mem) return 1;
    auto it = mem->attributes.find(uid("\\uhdm_unpacked_dims"));
    if (it == mem->attributes.end()) return 1;
    int n = it->second.as_int();
    return n >= 1 ? n : 1;
}

// A memory built from `logic [W-1:0] a[R][C]` holds R*C words in row-major
// order (the FIRST unpacked dimension is the slowest): the word of `a[i][j]`
// is (i - lo0) * C + (j - lo1).  Before this, create_memory_from_array sized
// the memory from the first range ONLY and every access used the first index
// as the word address -- the column then landed as a BIT of the word on a
// write and was ignored on a read (RSD's SourceCAM `srcRegNum[N][SRC]`,
// written at `[dispatchPtr[i]][j]`, read back the wrong register numbers).
bool UhdmImporter::mem_linear_address_specs(RTLIL::Memory* mem, const std::vector<RTLIL::SigSpec>& idx,
                                            RTLIL::SigSpec& addr) {
    int nd = mem_unpacked_dims(mem);
    if (nd < 2 || (int)idx.size() < nd) return false;
    std::vector<int> sizes(nd), los(nd);
    for (int k = 0; k < nd; k++) {
        auto si = mem->attributes.find(uid(RTLIL::escape_id(stringf("uhdm_dim_size_%d", k))));
        auto li = mem->attributes.find(uid(RTLIL::escape_id(stringf("uhdm_dim_lo_%d", k))));
        if (si == mem->attributes.end() || li == mem->attributes.end()) return false;
        sizes[k] = si->second.as_int();
        los[k] = li->second.as_int();
        if (sizes[k] <= 0) return false;
    }
    int abits = 1;
    while ((1 << abits) < mem->size) abits++;
    const int W = 32;
    RTLIL::SigSpec acc(RTLIL::Const(0, W));
    bool all_const = true;
    long long cval = 0;
    for (int k = 0; k < nd; k++) {
        int stride = 1;
        for (int m2 = k + 1; m2 < nd; m2++) stride *= sizes[m2];
        RTLIL::SigSpec v = idx[k];
        if (v.empty()) return false;
        if (v.is_fully_const()) {
            long long iv = v.as_int();
            cval += (iv - los[k]) * stride;
            continue;
        }
        all_const = false;
        if (v.size() < W) v.extend_u0(W, false);
        else if (v.size() > W) v = v.extract(0, W);
        if (los[k] != 0) v = module->Sub(NEW_ID, v, RTLIL::SigSpec(RTLIL::Const(los[k], W)));
        if (stride != 1) v = module->Mul(NEW_ID, v, RTLIL::SigSpec(RTLIL::Const(stride, W)));
        acc = module->Add(NEW_ID, acc, v);
    }
    if (all_const) {
        addr = RTLIL::SigSpec(RTLIL::Const((int)cval, abits));
        return true;
    }
    if (cval != 0) acc = module->Add(NEW_ID, acc, RTLIL::SigSpec(RTLIL::Const((int)cval, W)));
    addr = acc.extract(0, abits);
    return true;
}

bool UhdmImporter::mem_linear_address(RTLIL::Memory* mem, const std::vector<const UHDM::any*>& idx,
                                      RTLIL::SigSpec& addr,
                                      const std::map<std::string, RTLIL::SigSpec>* input_mapping) {
    int nd = mem_unpacked_dims(mem);
    if (nd < 2 || (int)idx.size() < nd) return false;
    std::vector<RTLIL::SigSpec> specs;
    // An index is SELF-DETERMINED (LRM 11.6.1).  The surrounding context
    // width must not reach it: in `m[0][a + 1'b1] == ...` over 16-bit words
    // the sum was imported at 16 bits, so at a == 7 it carried into the next
    // ROW instead of wrapping to 0 (YosysHQ/yosys#6550).
    int saved_ctx = expression_context_width;
    expression_context_width = 0;
    for (int k = 0; k < nd; k++) {
        const UHDM::expr* e = any_cast<const UHDM::expr*>(idx[k]);
        if (!e) { expression_context_width = saved_ctx; return false; }
        RTLIL::SigSpec v;
        if (e->VpiType() == vpiOperation && !current_loop_substitutions.empty())
            v = import_operation_with_substitution(any_cast<const UHDM::operation*>(e),
                                                   current_loop_substitutions);
        else
            v = import_expression(e, input_mapping);
        if (v.empty()) { expression_context_width = saved_ctx; return false; }
        specs.push_back(v);
    }
    expression_context_width = saved_ctx;
    return mem_linear_address_specs(mem, specs, addr);
}

bool UhdmImporter::parse_mem_partial_select(const UHDM::var_select* vs,
                                            const UHDM::expr*& addr_expr, int& lo, int& hi,
                                            int mem_word_width,
                                            RTLIL::SigSpec* lin_addr,
                                            const std::map<std::string, RTLIL::SigSpec>* input_mapping) {
    addr_expr = nullptr;
    if (lin_addr) *lin_addr = RTLIL::SigSpec();
    const UHDM::any* sel = nullptr;
    const UHDM::expr* second = nullptr;
    if (!vs->Exprs()) return false;
    RTLIL::Memory* memp = nullptr;
    {
        RTLIL::IdString mid = resolve_mem_id(std::string(vs->VpiName()));
        if (module->memories.count(mid)) memp = module->memories.at(mid);
    }
    // Exprs() = [address, (element index,) selector], POSITIONALLY.  The
    // address is always the first entry and may itself be a part-select
    // (`mem_reg[wr_cmd_addr[SEG_ADDR_WIDTH*n +: W]][i*8 +: 8]`, verilog-pcie
    // dma_psdpram): classifying entries by TYPE took that address as the
    // selector, found no address and bailed, so the byte-enable write was
    // imported as a $memrd and its data landed on the read wire.  The
    // selector is the LAST entry when it is a part/indexed-part select; a
    // plain last entry (`mem[addr][bit]`) is a single-bit select.
    {
        auto& ex = *vs->Exprs();
        if (ex.empty()) return false;
        addr_expr = any_cast<const UHDM::expr*>(ex[0]);
        int nd = mem_unpacked_dims(memp);
        if (nd >= 2) {
            // Multi-dimensional memory: the first nd entries are the word
            // address (linearized by mem_linear_address); whatever follows
            // selects within the word exactly as the second index / the
            // trailing part-select does on a one-dimensional memory.
            if (!lin_addr || (int)ex.size() < nd) return false;
            std::vector<const UHDM::any*> idx(ex.begin(), ex.begin() + nd);
            for (auto a : idx) {
                int t = a->VpiType();
                if (t == vpiPartSelect || t == vpiIndexedPartSelect) return false;
            }
            if (!mem_linear_address(memp, idx, *lin_addr, input_mapping)) return false;
            if ((int)ex.size() == nd) {
                lo = 0;
                hi = mem_word_width - 1;
                return true;
            }
            auto last = ex.back();
            int t = last->VpiType();
            if (t == vpiPartSelect || t == vpiIndexedPartSelect) {
                sel = last;
                if ((int)ex.size() >= nd + 2) second = any_cast<const UHDM::expr*>(ex[nd]);
            } else {
                second = any_cast<const UHDM::expr*>(ex[nd]);
            }
        } else if (ex.size() >= 2) {
            auto last = ex.back();
            int t = last->VpiType();
            if (t == vpiPartSelect || t == vpiIndexedPartSelect) {
                sel = last;
                if (ex.size() >= 3) second = any_cast<const UHDM::expr*>(ex[1]);
            } else {
                second = any_cast<const UHDM::expr*>(ex[1]);
            }
        }
    }
    if (!addr_expr) return false;
    if (!sel) {
        // No range selector: `mem[addr][j]`.  On a memory whose WORD is a
        // packed array (`logic [3:0][7:0] ram [DEPTH-1:0]`, recorded as
        // packed_outer_dim) `j` picks a whole ELEMENT -- the byte lane of
        // adams-bridge's abr_1r1w_be_ram, written `ram[waddr_i][i] <=
        // wdata_i[i]` under the strobe loop.  Taken as a single BIT, lane i
        // wrote one bit at bit i and the word read back as 0...0100 (98
        // diverging co-simulated cycles, read_slang clean).  A plain word
        // (no packed_outer_dim) keeps the single-bit meaning.
        if (!second) return false;
        RTLIL::SigSpec b = import_expression(second);
        if (!b.is_fully_const()) return false;
        int outer = 0;
        if (memp) {
            auto it = memp->attributes.find(uid("\\packed_outer_dim"));
            if (it != memp->attributes.end()) outer = it->second.as_int();
        }
        if (outer > 1 && mem_word_width > 0 && mem_word_width % outer == 0) {
            int stride = mem_word_width / outer;
            lo = b.as_int() * stride;
            hi = lo + stride - 1;
            return lo >= 0 && hi < mem_word_width;
        }
        lo = hi = b.as_int();
        return true;
    }
    // `mem[addr][j][sel]`: the memory WORD is itself a packed array and `j`
    // picks one of its elements.  `second` holds that index; it used to be
    // parsed and then dropped, so every element wrote at element 0's offset
    // (CVA6's byte-enable SRAM wrote word j's bytes into word 0).  Fold it into
    // the offset once the selector below has produced lo/hi.
    int mid_offset = 0;
    if (second && mem_word_width > 0) {
        RTLIL::SigSpec m = import_expression(second);
        if (!m.is_fully_const()) return false;   // dynamic element index: not this path
        int outer = 0;
        if (auto memp = module->memories.count(resolve_mem_id(std::string(vs->VpiName())))
                            ? module->memories.at(resolve_mem_id(std::string(vs->VpiName())))
                            : nullptr) {
            auto it = memp->attributes.find(uid("\\packed_outer_dim"));
            if (it != memp->attributes.end()) outer = it->second.as_int();
        }
        if (outer <= 0) return false;            // unknown geometry: do not guess
        int stride = mem_word_width / outer;
        if (stride <= 0 || stride * outer != mem_word_width) return false;
        mid_offset = m.as_int() * stride;
    } else if (second) {
        // A middle index with no word width to scale by — cannot place it.
        return false;
    }

    if (sel->VpiType() == vpiPartSelect) {
        auto ps = any_cast<const part_select*>(sel);
        RTLIL::SigSpec l = import_expression(ps->Left_range());
        RTLIL::SigSpec r = import_expression(ps->Right_range());
        if (!l.is_fully_const() || !r.is_fully_const()) return false;
        lo = std::min(l.as_int(), r.as_int()) + mid_offset;
        hi = std::max(l.as_int(), r.as_int()) + mid_offset;
        return true;
    }
    // indexed_part_select: `[base +: width]` (type 1) or `[base -: width]` (2)
    auto ips = any_cast<const indexed_part_select*>(sel);
    RTLIL::SigSpec base = import_expression(ips->Base_expr());
    RTLIL::SigSpec width = import_expression(ips->Width_expr());
    if (!base.is_fully_const() || !width.is_fully_const()) return false;
    int b = base.as_int(), w = width.as_int();
    if (ips->VpiIndexedPartSelectType() == 2) {   // -:
        hi = b; lo = b - w + 1;
    } else {                                       // +:
        lo = b; hi = b + w - 1;
    }
    lo += mid_offset;
    hi += mid_offset;
    return true;
}

// `mem[addr].field` -- a hier_path [bit_select mem(addr), ref_obj field] -- on
// a memory whose words are a struct / VHDL record: a partial-word access, the
// field's bits of the addressed word.  A block-local static array of records
// (a VHDL process `variable mem : memtype`) is a memory, and neither its field
// writes nor its field reads were imported ("Could not resolve struct member
// access 'mem.d1'", GhdlSynth mem03 ram01 / ram02, #2090).
bool UhdmImporter::mem_field_select(const UHDM::any* e, std::string& mem_name,
                                    const UHDM::expr*& addr, int& lo, int& w) {
    auto hp = dynamic_cast<const UHDM::hier_path*>(e);
    if (!hp || !module || !hp->Path_elems() || hp->Path_elems()->size() != 2) return false;
    auto& pe = *hp->Path_elems();
    if (pe[0]->UhdmType() != uhdmbit_select || pe[1]->UhdmType() != uhdmref_obj) return false;
    auto bs = any_cast<const UHDM::bit_select*>(pe[0]);
    std::string n(bs->VpiName());
    RTLIL::IdString mid = resolve_mem_id(n);
    if (n.empty() || !module->memories.count(mid)) return false;
    const UHDM::typespec* ets = unpacked_array_elem_struct_ts(n, bs->Actual_group(), current_instance, nullptr);
    int off = 0, mw = 0;
    std::string fname(pe[1]->VpiName());
    if (!ets || fname.empty() ||
        !calculate_struct_member_offset(ets, fname, current_instance, off, mw) || mw <= 0)
        return false;
    if (off < 0 || off + mw > module->memories.at(mid)->width) return false;
    addr = dynamic_cast<const UHDM::expr*>(bs->VpiIndex());
    if (!addr) return false;
    mem_name = RTLIL::unescape_id(ustr(mid));
    lo = off;
    w = mw;
    return true;
}

bool UhdmImporter::is_memory_write(const assignment* assign, RTLIL::Module* module) {
    if (!assign || !module) return false;
    
    if (auto lhs = assign->Lhs()) {
        if (lhs->VpiType() == vpiHierPath) {
            std::string mn; const UHDM::expr* a = nullptr; int lo = 0, w = 0;
            return mem_field_select(lhs, mn, a, lo, w);
        }
        if (lhs->VpiType() == vpiBitSelect) {
            const bit_select* bit_sel = any_cast<const bit_select*>(lhs);
            std::string signal_name = std::string(bit_sel->VpiName());
            RTLIL::IdString mem_id = resolve_mem_id(signal_name);
            return module->memories.count(mem_id) > 0;
        }
        // Partial (byte-enable) memory write: `mem[addr][hi:lo] <= data`.
        // UHDM represents the LHS as a var_select whose VpiName is the memory.
        if (lhs->VpiType() == vpiVarSelect) {
            const var_select* vs = any_cast<const var_select*>(lhs);
            RTLIL::IdString mem_id = resolve_mem_id(std::string(vs->VpiName()));
            return module->memories.count(mem_id) > 0;
        }
    }
    return false;
}

// Helper function to scan a statement tree for memory writes
// Collect, in source order, the LHS bit_select node of every memory-write
// statement, grouped by memory name.  Recurses through the same control-flow
// constructs as scan_for_memory_writes so the order matches body import.
void UhdmImporter::collect_memory_write_lhs(const any* stmt,
        std::map<std::string, std::vector<const any*>>& out, RTLIL::Module* module) {
    if (!stmt || !module) return;
    switch (stmt->VpiType()) {
        case vpiAssignment:
        case vpiAssignStmt: {
            const assignment* assign = require_assignment(stmt, "collect_memory_write_lhs");
            if (is_memory_write(assign, module)) {
                if (auto lhs = assign->Lhs()) {
                    if (lhs->VpiType() == vpiBitSelect) {
                        const bit_select* bit_sel = any_cast<const bit_select*>(lhs);
                        out[RTLIL::unescape_id(ustr(resolve_mem_id(std::string(bit_sel->VpiName()))))].push_back(lhs);
                    } else if (lhs->VpiType() == vpiVarSelect) {
                        const var_select* vs = any_cast<const var_select*>(lhs);
                        out[RTLIL::unescape_id(ustr(resolve_mem_id(std::string(vs->VpiName()))))].push_back(lhs);
                    } else if (lhs->VpiType() == vpiHierPath) {
                        std::string mn; const UHDM::expr* a = nullptr; int lo = 0, w = 0;
                        if (mem_field_select(lhs, mn, a, lo, w)) out[mn].push_back(lhs);
                    }
                }
            }
            break;
        }
        case vpiBegin:
        case vpiNamedBegin: {
            if (VectorOfany* stmts = begin_block_stmts(stmt))
                for (auto s : *stmts)
                    collect_memory_write_lhs(s, out, module);
            break;
        }
        case vpiIf: {
            const UHDM::if_stmt* s = any_cast<const UHDM::if_stmt*>(stmt);
            if (auto t = s->VpiStmt()) collect_memory_write_lhs(t, out, module);
            break;
        }
        case vpiIfElse: {
            const if_else* s = any_cast<const if_else*>(stmt);
            if (auto t = s->VpiStmt()) collect_memory_write_lhs(t, out, module);
            if (auto e = s->VpiElseStmt()) collect_memory_write_lhs(e, out, module);
            break;
        }
        case vpiCase: {
            const case_stmt* cs = any_cast<const case_stmt*>(stmt);
            if (cs->Case_items())
                for (auto ci : *cs->Case_items())
                    if (auto s = ci->Stmt()) collect_memory_write_lhs(s, out, module);
            break;
        }
        case vpiFor: {
            const for_stmt* f = any_cast<const for_stmt*>(stmt);
            if (auto b = f->VpiStmt()) collect_memory_write_lhs(b, out, module);
            break;
        }
        case vpiForeachStmt: {
            auto fe = any_cast<const UHDM::foreach_stmt*>(stmt);
            if (auto b = fe->VpiStmt()) collect_memory_write_lhs(b, out, module);
            break;
        }
        case vpiRepeat: {
            const UHDM::repeat* r = any_cast<const UHDM::repeat*>(stmt);
            if (auto b = r->VpiStmt()) collect_memory_write_lhs(b, out, module);
            break;
        }
        default:
            break;
    }
}

void UhdmImporter::scan_for_memory_writes(const any* stmt, std::set<std::string>& memory_names, RTLIL::Module* module) {
    if (!stmt || !module) return;

    switch (stmt->VpiType()) {
        case vpiAssignment:
        case vpiAssignStmt: {
            const assignment* assign = require_assignment(stmt, "scan_for_memory_writes");
            if (is_memory_write(assign, module)) {
                if (auto lhs = assign->Lhs()) {
                    if (lhs->VpiType() == vpiBitSelect) {
                        const bit_select* bit_sel = any_cast<const bit_select*>(lhs);
                        std::string signal_name = std::string(bit_sel->VpiName());
                        // Key by the name the MEMORY is registered under: in a
                        // generate scope that is `<gen path>.<name>`.
                        memory_names.insert(RTLIL::unescape_id(ustr(resolve_mem_id(signal_name))));
                    } else if (lhs->VpiType() == vpiVarSelect) {
                        const var_select* vs = any_cast<const var_select*>(lhs);
                        memory_names.insert(RTLIL::unescape_id(
                            ustr(resolve_mem_id(std::string(vs->VpiName())))));
                    } else if (lhs->VpiType() == vpiHierPath) {
                        std::string mn; const UHDM::expr* a = nullptr; int lo = 0, w = 0;
                        if (mem_field_select(lhs, mn, a, lo, w)) memory_names.insert(mn);
                    }
                }
            }
            break;
        }
        case vpiBegin:
        case vpiNamedBegin: {
            VectorOfany* stmts = begin_block_stmts(stmt);
            if (stmts) {
                for (auto sub_stmt : *stmts) {
                    scan_for_memory_writes(sub_stmt, memory_names, module);
                }
            }
            break;
        }
        case vpiIf: {
            const UHDM::if_stmt* if_stmt = any_cast<const UHDM::if_stmt*>(stmt);
            if (auto then_stmt = if_stmt->VpiStmt()) {
                scan_for_memory_writes(then_stmt, memory_names, module);
            }
            break;
        }
        case vpiIfElse: {
            const if_else* if_else_stmt = any_cast<const if_else*>(stmt);
            if (auto then_stmt = if_else_stmt->VpiStmt()) {
                scan_for_memory_writes(then_stmt, memory_names, module);
            }
            if (auto else_stmt = if_else_stmt->VpiElseStmt()) {
                scan_for_memory_writes(else_stmt, memory_names, module);
            }
            break;
        }
        case vpiCase: {
            const case_stmt* case_stmt_obj = any_cast<const case_stmt*>(stmt);
            if (case_stmt_obj->Case_items()) {
                for (auto case_item : *case_stmt_obj->Case_items()) {
                    if (auto case_item_stmt = case_item->Stmt()) {
                        scan_for_memory_writes(case_item_stmt, memory_names, module);
                    }
                }
            }
            break;
        }
        case vpiFor: {
            const for_stmt* for_loop = any_cast<const for_stmt*>(stmt);
            if (auto body = for_loop->VpiStmt()) {
                scan_for_memory_writes(body, memory_names, module);
            }
            break;
        }
        case vpiForeachStmt: {
            auto fe = any_cast<const UHDM::foreach_stmt*>(stmt);
            if (auto body = fe->VpiStmt()) scan_for_memory_writes(body, memory_names, module);
            break;
        }
        case vpiRepeat: {
            const UHDM::repeat* repeat_s = any_cast<const UHDM::repeat*>(stmt);
            if (auto body = repeat_s->VpiStmt()) {
                scan_for_memory_writes(body, memory_names, module);
            }
            break;
        }
    }
}

// Collect the base names of `(* mem2reg *)`-expanded arrays written with a
// DYNAMIC (non-constant) index anywhere in the statement tree.  Such an array
// is flattened to per-element wires \base[0..N-1] (no $memory object), so a
// write `base[idx] <= ...` with a variable idx is the marker.  Used by the
// async-reset always_ff path to register every element as its own FF.
void UhdmImporter::collect_dynamic_expanded_array_writes(
        const any* stmt, std::set<std::string>& names, RTLIL::Module* module) {
    if (!stmt || !module) return;
    auto record = [&](const std::string& base, const any* idx) {
        if (base.empty()) return;
        // The write is only *dynamic* if the index does not resolve to a
        // constant.  A genvar-unrolled write `arr[i] <= …` has `i` as a
        // ref_obj (VpiType != vpiConstant) that nonetheless resolves to a
        // constant element via the gen-scope — checking the raw node type
        // alone wrongly flags it as dynamic and registers the WHOLE array in
        // every unrolled process, so each element gets conflicting async-reset
        // values (Ibex ibex_id_stage's `for (genvar i) imd_val_q[i] <= '0`
        // -> proc_arst "async reset yields non-constant value").
        bool const_idx = false;
        if (idx) {
            // A procedural loop variable (`for (int i …) arr[i] <= …` — the
            // loop is unrolled later, so `i` is neither a wire nor in
            // loop_values yet): importing it here only warned "unknown
            // signal" and left a junk 1-bit `\i` wire behind.  It is
            // dynamic by construction — skip the probe.
            bool proc_loop_var = false;
            if (idx->VpiType() == vpiRefObj) {
                auto ro = any_cast<const ref_obj*>(idx);
                std::string rn = std::string(ro->VpiName());
                const any* act = ro->Actual_group();
                if (act && (act->UhdmType() == uhdmint_var ||
                            act->UhdmType() == uhdminteger_var) &&
                    !loop_values.count(rn) && !find_wire_in_scope(rn))
                    proc_loop_var = true;
            }
            if (proc_loop_var) const_idx = false;
            else if (idx->VpiType() == vpiConstant) const_idx = true;
            else if (auto e = dynamic_cast<const expr*>(idx)) {
                RTLIL::SigSpec s = import_expression(e);
                if (s.is_fully_const()) const_idx = true;
            }
        }
        if (const_idx) return;
        // Expanded array, not a real $memory: a low element wire exists.
        if (!module->memories.count(uid(RTLIL::escape_id(base))) &&
            expanded_array_low(base) >= 0)
            names.insert(base);
    };
    switch (stmt->VpiType()) {
        case vpiAssignment:
        case vpiAssignStmt: {
            const assignment* assign = require_assignment(stmt, "collect_dynamic_expanded_array_writes");
            if (auto lhs = assign->Lhs()) {
                // A BYTE-ENABLED write `base[idx][j*W +: W] <= …` (tech_cells
                // generic tc_sram, which every CVA6 cache SRAM instantiates)
                // reaches us as a VAR_SELECT, so matching only vpiBitSelect
                // missed it: the array was never
                // registered per-element, no `$0\base[k]` temps were made, and
                // emit_dynamic_unpacked_array_elem_write's case actions -- which
                // fall back to the RAW element wire when the temp is absent --
                // were never committed by a sync rule.  The SRAM writes were
                // silently DROPPED, leaving every element undriven and
                // self-referential (17416 logic loops in CVA6 wt_dcache).
                if (lhs->VpiType() == vpiVarSelect) {
                    // Surelog emits `base[idx][j*W +: W]` as a var_select whose
                    // Exprs() are the index expressions; the FIRST is the
                    // element index.
                    if (auto vs = any_cast<const UHDM::var_select*>(lhs))
                        if (vs->Exprs() && !vs->Exprs()->empty())
                            record(std::string(vs->VpiName()), (*vs->Exprs())[0]);
                } else if (lhs->VpiType() == vpiBitSelect) {
                    const bit_select* bs = any_cast<const bit_select*>(lhs);
                    record(std::string(bs->VpiName()), bs->VpiIndex());
                }
            }
            break;
        }
        case vpiBegin:
        case vpiNamedBegin: {
            if (VectorOfany* stmts = begin_block_stmts(stmt))
                for (auto s : *stmts) collect_dynamic_expanded_array_writes(s, names, module);
            break;
        }
        case vpiIf: {
            const UHDM::if_stmt* s = any_cast<const UHDM::if_stmt*>(stmt);
            if (s->VpiStmt()) collect_dynamic_expanded_array_writes(s->VpiStmt(), names, module);
            break;
        }
        case vpiIfElse: {
            const if_else* s = any_cast<const if_else*>(stmt);
            if (s->VpiStmt()) collect_dynamic_expanded_array_writes(s->VpiStmt(), names, module);
            if (s->VpiElseStmt()) collect_dynamic_expanded_array_writes(s->VpiElseStmt(), names, module);
            break;
        }
        case vpiCase: {
            const case_stmt* cs = any_cast<const case_stmt*>(stmt);
            if (cs->Case_items())
                for (auto ci : *cs->Case_items())
                    if (ci->Stmt()) collect_dynamic_expanded_array_writes(ci->Stmt(), names, module);
            break;
        }
        case vpiFor: {
            const for_stmt* f = any_cast<const for_stmt*>(stmt);
            if (f->VpiStmt()) collect_dynamic_expanded_array_writes(f->VpiStmt(), names, module);
            break;
        }
        case vpiForeachStmt: {
            auto fe = any_cast<const UHDM::foreach_stmt*>(stmt);
            if (fe->VpiStmt()) collect_dynamic_expanded_array_writes(fe->VpiStmt(), names, module);
            break;
        }
        case vpiRepeat: {
            const UHDM::repeat* r = any_cast<const UHDM::repeat*>(stmt);
            if (r->VpiStmt()) collect_dynamic_expanded_array_writes(r->VpiStmt(), names, module);
            break;
        }
    }
}

// Helper: return true if the statement tree contains a for loop (at any depth).
bool UhdmImporter::has_for_loop(const any* stmt) {
    if (!stmt) return false;
    int type = stmt->VpiType();
    if (type == vpiFor) return true;
    if (type == vpiBegin || type == vpiNamedBegin) {
        VectorOfany* stmts = begin_block_stmts(stmt);
        if (stmts) for (auto s : *stmts) if (has_for_loop(s)) return true;
    }
    if (type == vpiIf) {
        const UHDM::if_stmt* if_s = any_cast<const UHDM::if_stmt*>(stmt);
        if (if_s->VpiStmt() && has_for_loop(if_s->VpiStmt())) return true;
    }
    if (type == vpiIfElse) {
        const if_else* if_e = any_cast<const if_else*>(stmt);
        if (if_e->VpiStmt() && has_for_loop(if_e->VpiStmt())) return true;
        if (if_e->VpiElseStmt() && has_for_loop(if_e->VpiElseStmt())) return true;
    }
    return false;
}

// Helper: return true if the always_ff body requires the old import_statement_sync path.
// The comb path handles for loops at the top level of a Process (via the vpiFor case in
// import_statement_comb(Process*)), but fails in two situations:
//  1. vpiRepeat loops (not handled at all in import_statement_comb)
//  2. vpiFor loops nested inside a conditional (CaseRule* version lacks vpiFor)
// In either case, fall back to import_statement_sync which handles these via
// import_statement_with_loop_vars / the vpiRepeat handler.
// Is `e` built only from constants, parameters and the given loop
// variables (a constant once the loop is unrolled)?
bool UhdmImporter::expr_only_loop_vars(const any* e, const std::vector<std::string>& lvs) {
    if (!e) return false;
    switch (e->UhdmType()) {
        case uhdmconstant: return true;
        case uhdmref_obj: {
            auto r = any_cast<const ref_obj*>(e);
            std::string n(r->VpiName());
            for (const auto& v : lvs) if (v == n) return true;
            auto ag = r->Actual_group();
            return ag && (ag->UhdmType() == uhdmparameter);
        }
        case uhdmoperation: {
            auto op = any_cast<const operation*>(e);
            if (!op->Operands()) return false;
            for (auto o : *op->Operands())
                if (!expr_only_loop_vars(o, lvs)) return false;
            return true;
        }
        default: return false;
    }
}

bool UhdmImporter::needs_sync_path(const any* stmt, bool inside_conditional) {
    if (!stmt) return false;
    int type = stmt->VpiType();

    // vpiRepeat is not handled by import_statement_comb at all.
    if (type == vpiRepeat) return true;

    // Dynamic indexed-part-select on the LHS of a non-blocking assignment
    // (e.g. `dout[ctrl*sel +: 16] <= din`) requires a read-modify-write
    // pattern over the *full* base wire — `import_statement_comb` would
    // otherwise treat the slice wire returned by import_indexed_part_select
    // as an FF target, leaving the real base wire undriven.  The sync path
    // (import_assignment_sync) has the proper handler for this.
    if (type == vpiAssignment) {
        auto a = any_cast<const assignment*>(stmt);
        if (a && a->Lhs() && a->Lhs()->VpiType() == vpiIndexedPartSelect) {
            auto ips = any_cast<const indexed_part_select*>(a->Lhs());
            // A base built only from enclosing LOOP variables (`s[x*4 +: 4]`
            // in `for (int x ...)`) is a constant in every unrolled copy.
            if (ips && ips->Base_expr() &&
                ips->Base_expr()->VpiType() != vpiConstant &&
                !expr_only_loop_vars(ips->Base_expr(), nsp_loop_vars_))
                return true;
        }
    }

    // A for loop: both comb importers unroll it (the CaseRule one inside a
    // conditional too), so only its body decides.  The sync path this used
    // to force for a loop inside a conditional threads no blocking value
    // through the unrolled writes: `if (ben[x]) s[x*4 +: 4] = d[x*4 +: 4];
    // q <= s;` read s a clock late.
    if (type == vpiFor) {
        const for_stmt* fs = any_cast<const for_stmt*>(stmt);
        const any* init = (fs->VpiForInitStmts() && !fs->VpiForInitStmts()->empty())
                              ? fs->VpiForInitStmts()->at(0) : fs->VpiForInitStmt();
        std::string lv;
        if (auto a = dynamic_cast<const assignment*>(init))
            if (a->Lhs()) lv = std::string(a->Lhs()->VpiName());
        if (!lv.empty()) nsp_loop_vars_.push_back(lv);
        bool r = fs->VpiStmt() && needs_sync_path(fs->VpiStmt(), inside_conditional);
        if (!lv.empty()) nsp_loop_vars_.pop_back();
        return r;
    }

    // Conditionals flip the flag for their bodies.
    if (type == vpiIf) {
        const UHDM::if_stmt* if_s = any_cast<const UHDM::if_stmt*>(stmt);
        if (if_s->VpiStmt() && needs_sync_path(if_s->VpiStmt(), true)) return true;
        return false;
    }
    if (type == vpiIfElse) {
        const if_else* if_e = any_cast<const if_else*>(stmt);
        if (if_e->VpiStmt() && needs_sync_path(if_e->VpiStmt(), true)) return true;
        if (if_e->VpiElseStmt() && needs_sync_path(if_e->VpiElseStmt(), true)) return true;
        return false;
    }
    if (type == vpiCase) {
        const case_stmt* cs = any_cast<const case_stmt*>(stmt);
        if (cs->Case_items()) {
            for (auto ci : *cs->Case_items()) {
                if (ci->Stmt() && needs_sync_path(ci->Stmt(), true)) return true;
            }
        }
        return false;
    }
    if (type == vpiBegin || type == vpiNamedBegin) {
        VectorOfany* stmts = begin_block_stmts(stmt);
        if (stmts) {
            for (auto s : *stmts) {
                if (needs_sync_path(s, inside_conditional)) return true;
            }
        }
    }
    return false;
}

// Find assignment statement for a given LHS expression
const assignment* UhdmImporter::find_assignment_for_lhs(const any* stmt, const expr* lhs_expr) {
    if (!stmt || !lhs_expr) return nullptr;
    
    switch (stmt->VpiType()) {
        case vpiAssignment:
        case vpiAssignStmt: {
            auto assign = require_assignment(stmt, "find_assignment_for_lhs");
            if (assign->Lhs() == lhs_expr) {
                return assign;
            }
            break;
        }
        case vpiBegin:
        case vpiNamedBegin: {
            VectorOfany* stmts = begin_block_stmts(stmt);
            if (stmts) {
                for (auto s : *stmts) {
                    if (auto result = find_assignment_for_lhs(s, lhs_expr)) {
                        return result;
                    }
                }
            }
            break;
        }
        case vpiIfElse:
        case vpiIf: {
            auto if_st = any_cast<const UHDM::if_stmt*>(stmt);
            if (auto result = find_assignment_for_lhs(if_st->VpiStmt(), lhs_expr)) {
                return result;
            }
            if (stmt->VpiType() == vpiIfElse) {
                auto if_else_st = any_cast<const UHDM::if_else*>(stmt);
                if (if_else_st->VpiElseStmt()) {
                    if (auto result = find_assignment_for_lhs(if_else_st->VpiElseStmt(), lhs_expr)) {
                        return result;
                    }
                }
            }
            break;
        }
    }
    
    return nullptr;
}


// Check if an array is accessed only with constant indices
// Does the body of an async-reset process (two or more edges in its event
// control) write `array_name` inside its FIRST `if` arm -- the reset arm?
// Only that arm matters: a memory written in the clocked arm alone is a
// legitimate $mem whose reset leaves the storage untouched.
static bool stmt_writes_array_(const UHDM::any* st, const std::string& name) {
    if (!st) return false;
    switch (st->VpiType()) {
        case vpiAssignment: {
            auto as = any_cast<const UHDM::assignment*>(st);
            const UHDM::any* lhs = as ? as->Lhs() : nullptr;
            if (!lhs) return false;
            int t = lhs->VpiType();
            if (t == vpiBitSelect || t == vpiVarSelect || t == vpiRefObj ||
                t == vpiPartSelect || t == vpiIndexedPartSelect)
                return std::string(lhs->VpiName()) == name;
            return false;
        }
        case vpiBegin: {
            auto b = any_cast<const UHDM::begin*>(st);
            if (b && b->Stmts()) for (auto x : *b->Stmts()) if (stmt_writes_array_(x, name)) return true;
            return false;
        }
        case vpiNamedBegin: {
            auto b = any_cast<const UHDM::named_begin*>(st);
            if (b && b->Stmts()) for (auto x : *b->Stmts()) if (stmt_writes_array_(x, name)) return true;
            return false;
        }
        case vpiIfElse: {
            auto i = any_cast<const UHDM::if_else*>(st);
            return i && (stmt_writes_array_(i->VpiStmt(), name) || stmt_writes_array_(i->VpiElseStmt(), name));
        }
        case vpiIf: {
            auto i = any_cast<const UHDM::if_stmt*>(st);
            return i && stmt_writes_array_(i->VpiStmt(), name);
        }
        case vpiCase: {
            auto c = any_cast<const UHDM::case_stmt*>(st);
            if (c && c->Case_items()) for (auto it : *c->Case_items()) if (stmt_writes_array_(it, name)) return true;
            return false;
        }
        case vpiCaseItem: {
            auto ci = any_cast<const UHDM::case_item*>(st);
            return ci && stmt_writes_array_(ci->Stmt(), name);
        }
        case vpiFor: {
            auto f = any_cast<const UHDM::for_stmt*>(st);
            return f && stmt_writes_array_(f->VpiStmt(), name);
        }
        case vpiForeachStmt: {
            auto fe = any_cast<const UHDM::foreach_stmt*>(st);
            return fe && stmt_writes_array_(fe->VpiStmt(), name);
        }
        default: return false;
    }
}

static int count_edge_events_(const UHDM::any* e) {
    if (!e || e->VpiType() != vpiOperation) return 0;
    auto op = any_cast<const UHDM::operation*>(e);
    int t = op->VpiOpType();
    if (t == vpiPosedgeOp || t == vpiNegedgeOp) return 1;
    int n = 0;
    if (op->Operands()) for (auto x : *op->Operands()) n += count_edge_events_(x);
    return n;
}

// A `rising_edge` / `falling_edge` call anywhere under `x` (VHDL).
static bool has_vhdl_edge_call_(const UHDM::any* x, int depth = 0) {
    if (!x || depth > 64) return false;
    if (auto fc = dynamic_cast<const UHDM::func_call*>(x)) {
        std::string n = std::string(fc->VpiName());
        for (auto& ch : n) ch = (char)tolower((unsigned char)ch);
        if (n == "rising_edge" || n == "falling_edge") return true;
    }
    if (auto op = dynamic_cast<const UHDM::operation*>(x)) {
        if (op->Operands())
            for (auto o : *op->Operands()) if (has_vhdl_edge_call_(o, depth + 1)) return true;
        return false;
    }
    switch (x->VpiType()) {
        case vpiBegin: {
            auto b = any_cast<const UHDM::begin*>(x);
            if (b->Stmts()) for (auto s : *b->Stmts()) if (has_vhdl_edge_call_(s, depth + 1)) return true;
            return false;
        }
        case vpiIf: {
            auto i = any_cast<const UHDM::if_stmt*>(x);
            return has_vhdl_edge_call_(i->VpiCondition(), depth + 1) || has_vhdl_edge_call_(i->VpiStmt(), depth + 1);
        }
        case vpiIfElse: {
            auto i = any_cast<const UHDM::if_else*>(x);
            return has_vhdl_edge_call_(i->VpiCondition(), depth + 1) ||
                   has_vhdl_edge_call_(i->VpiStmt(), depth + 1) ||
                   has_vhdl_edge_call_(i->VpiElseStmt(), depth + 1);
        }
        default: return false;
    }
}

bool UhdmImporter::async_reset_arm_writes_array(const UHDM::any* proc_stmt, const std::string& array_name) {
    auto ec = dynamic_cast<const UHDM::event_control*>(proc_stmt);
    if (!ec) return false;
    // A VHDL process keeps its LEVEL sensitivity list (`process (rst, clk)`);
    // its async reset is `if rst = '1' then .. elsif rising_edge(clk)`, which
    // lower_vhdl_edge_process turns into the edge list later.  Recognise it
    // here by the shape: a first `if` whose test is no edge, with an edge in
    // its else (GhdlSynth issue2273 mc8051's `gprbit`, reset by an aggregate).
    const bool vhdl = is_vhdl_source(ec);
    if (!vhdl && count_edge_events_(ec->VpiCondition()) < 2) return false;
    const UHDM::any* body = ec->Stmt();
    // unwrap a begin block to its first statement
    for (int guard = 0; body && guard < 4; guard++) {
        if (body->VpiType() == vpiBegin) {
            auto b = any_cast<const UHDM::begin*>(body);
            body = (b && b->Stmts() && !b->Stmts()->empty()) ? b->Stmts()->front() : nullptr;
        } else if (body->VpiType() == vpiNamedBegin) {
            auto b = any_cast<const UHDM::named_begin*>(body);
            body = (b && b->Stmts() && !b->Stmts()->empty()) ? b->Stmts()->front() : nullptr;
        } else break;
    }
    if (!body) return false;
    const UHDM::any* arm = nullptr;
    if (vhdl) {
        if (body->VpiType() != vpiIfElse) return false;
        auto ie = any_cast<const UHDM::if_else*>(body);
        if (has_vhdl_edge_call_(ie->VpiCondition()) || !has_vhdl_edge_call_(ie->VpiElseStmt()))
            return false;
        arm = ie->VpiStmt();
    } else if (body->VpiType() == vpiIfElse) arm = any_cast<const UHDM::if_else*>(body)->VpiStmt();
    else if (body->VpiType() == vpiIf) arm = any_cast<const UHDM::if_stmt*>(body)->VpiStmt();
    return arm && stmt_writes_array_(arm, array_name);
}

bool UhdmImporter::has_only_constant_array_accesses(const std::string& array_name) {
    if (!module) return false;
    
    // We need to scan all processes in the module to check array accesses
    auto uhdm_module = current_instance;
    if (!uhdm_module) {
        return true;  // If no instance, assume constant access (will be unrolled)
    }

    // Always log this for debugging array issues
    uhdm_trace("UHDM: Checking array accesses for '%s' in %d module-level processes\n",
        array_name.c_str(),
        uhdm_module->Process() ? (int)uhdm_module->Process()->size() : 0);
    uhdm_trace("      Current instance: %p, Module: %p\n", current_instance, module);
    
    // Capture the module for lambda access
    auto rtlil_module = module;
    
    // Variables of the enclosing `for` loops whose init value is constant: the
    // importer UNROLLS such loops, so `data_reg[k+1] <= data_reg[k]` is a
    // constant-index write per iteration.  Scored as dynamic, verilog-ethernet's
    // axis_srl_fifo got a $mem that nothing wrote (the unrolled writes went to
    // element wires) and read 0 forever: 262 of 302 co-sim cycles diverged.
    std::set<std::string> loop_vars;
    // Inside an `initial` block a loop-written array is a TABLE
    // (`for (i) y_table[i] <= mylog2(i)` + `assign y = y_table[a]`, yosys
    // repwhile): keep it a $mem with a $meminit per word, as read_verilog does,
    // rather than 64 element wires.  Loop variables count as constant only in
    // always blocks, where unrolling yields per-element registers.
    bool scanning_initial = false;
    // Helper lambda to check if an expression is a constant
    std::function<bool(const UHDM::expr*)> is_constant_expr = [&, rtlil_module](const UHDM::expr* expr) -> bool {
        if (!expr) return true;
        
        switch (expr->VpiType()) {
            case vpiRefVar:
                return loop_vars.count(std::string(expr->VpiName())) > 0;
            case vpiConstant:  // vpiIntConst has the same value
            case vpiRealConst:
            case vpiStringConst:
            case vpiBinaryConst:
            case vpiOctConst:
            case vpiDecConst:
            case vpiHexConst:
                return true;
            
            case vpiRefObj: {
                if (loop_vars.count(std::string(expr->VpiName()))) return true;
                // Check if it's a parameter reference
                auto ref = any_cast<const ref_obj*>(expr);
                if (ref) {
                    std::string ref_name = std::string(ref->VpiName());
                    // Check if it's a parameter
                    if (rtlil_module->parameter_default_values.count(uid(RTLIL::escape_id(ref_name)))) {
                        return true;  // Parameters are constant
                    }
                    // A GENVAR is constant too, and is not in
                    // parameter_default_values: Surelog elaborates it into a
                    // per-generate-instance `parameter` carrying the iteration
                    // value.  ibex_icache's `fill_data_d[fb]` (fb = genvar) is
                    // read inside an always_ff, and without this the array
                    // looks dynamically indexed and is turned into a $mem even
                    // though every element is driven by its own continuous
                    // assignment.
                    if (auto act = ref->Actual_group()) {
                        if (act->UhdmType() == uhdmconstant)
                            return true;
                        if (act->UhdmType() == uhdmparameter) {
                            auto par = any_cast<const UHDM::parameter*>(act);
                            if (par && !std::string(par->VpiValue()).empty())
                                return true;
                        }
                    }
                }
                return false;
            }
            
            case vpiOperation: {
                // Check if all operands are constant
                auto op = any_cast<const operation*>(expr);
                if (op && op->Operands()) {
                    for (auto operand : *op->Operands()) {
                        if (!is_constant_expr(any_cast<const UHDM::expr*>(operand))) {
                            return false;
                        }
                    }
                    return true;
                }
                return false;
            }
            
            default:
                return false;
        }
    };
    
    // Helper lambda to check array accesses in an expression
    std::function<bool(const UHDM::any*, int)> check_array_access = [&](const UHDM::any* stmt, int cur_depth) -> bool {
        if (!stmt) return true;
        
        // Debug: log statement type
        if (cur_depth <= 5) {  // Only log first few levels to avoid spam
            uhdm_trace("      [Depth %d] Checking statement type: %d\n", cur_depth, stmt->VpiType());
        }
        
        switch (stmt->VpiType()) {
            case vpiBitSelect: {
                auto bit_sel = any_cast<const bit_select*>(stmt);
                if (bit_sel && bit_sel->VpiParent()) {
                    // Check if this is accessing our array
                    std::string parent_name = std::string(bit_sel->VpiName());
                    
                    // Debug log to see all bit selects
                    uhdm_trace("      Found bit_select with name='%s'\n", parent_name.c_str());
                    
                    // Sometimes the parent is the array reference
                    if (bit_sel->VpiParent()->VpiType() == vpiRefObj) {
                        auto ref = any_cast<const ref_obj*>(bit_sel->VpiParent());
                        if (ref) {
                            parent_name = std::string(ref->VpiName());
                        }
                    }
                    
                    if (mode_debug) {
                        uhdm_trace("      Checking bit_select: parent_name='%s', array_name='%s'\n", 
                            parent_name.c_str(), array_name.c_str());
                    }
                    
                    if (parent_name == array_name) {
                        // This is an access to our array - check if index is constant
                        if (mode_debug) {
                            uhdm_trace("      Found access to array %s\n", array_name.c_str());
                        }
                        if (!is_constant_expr(bit_sel->VpiIndex())) {
                            if (mode_debug) {
                                uhdm_trace("      Array %s has non-constant index access!\n", array_name.c_str());
                            }
                            return false;  // Non-constant access found
                        } else {
                            if (mode_debug) {
                                uhdm_trace("      Array %s access with constant index\n", array_name.c_str());
                            }
                        }
                    }
                }
                // Don't recursively check parent - we'll visit it through normal traversal
                break;
            }

            case vpiVarSelect: {
                // A BYTE-ENABLE memory write -- `Memory[addr][lo +: w] <= d`,
                // the shape every firtool-generated SRAM model uses -- arrives
                // as ONE var_select (VpiName = the array, Exprs() = [address,
                // selector]), not as a bit_select.  Without this case the scan
                // never sees the dynamic address, calls the array constant-
                // indexed and degrades it to per-element registers: XiangShan's
                // array_8192x432 expanded to 278558 $eq/$mux cells instead of
                // one $mem (read_slang and read_verilog both infer the memory).
                auto vs = any_cast<const var_select*>(stmt);
                if (vs && std::string(vs->VpiName()) == array_name && vs->Exprs()) {
                    for (auto idx : *vs->Exprs()) {
                        if (!idx) continue;
                        // A part-select / indexed part-select tail selects
                        // WITHIN the word; only the array indices in front of
                        // it decide whether this array can be unrolled into
                        // per-element registers.
                        if (idx->VpiType() == vpiPartSelect ||
                            idx->VpiType() == vpiIndexedPartSelect)
                            continue;
                        if (!is_constant_expr(idx)) {
                            if (mode_debug) {
                                uhdm_trace("      Array %s has non-constant var_select index!\n",
                                    array_name.c_str());
                            }
                            return false;
                        }
                    }
                }
                break;
            }

            case vpiAssignment: {
                auto assign = any_cast<const assignment*>(stmt);
                if (assign) {
                    // Check both LHS and RHS for array accesses
                    // These might be bit_selects
                    if (assign->Lhs()) {
                        uhdm_trace("        Assignment LHS type: %d\n", assign->Lhs()->VpiType());
                        if (!check_array_access(assign->Lhs(), cur_depth + 1)) return false;
                    }
                    if (assign->Rhs()) {
                        uhdm_trace("        Assignment RHS type: %d\n", assign->Rhs()->VpiType());
                        if (!check_array_access(assign->Rhs(), cur_depth + 1)) return false;
                    }
                }
                break;
            }
            
            case vpiBegin:
            case vpiNamedBegin: {
                VectorOfany* stmts = begin_block_stmts(stmt);
                if (stmts) {
                    uhdm_trace("        Begin block has %d statements\n", (int)stmts->size());
                    for (auto sub_stmt : *stmts) {
                        uhdm_trace("        Begin sub-statement type: %d\n", sub_stmt->VpiType());
                        if (!check_array_access(sub_stmt, cur_depth + 1)) return false;
                    }
                } else {
                    uhdm_trace("        Begin block has no statements\n");
                }
                break;
            }

            case vpiIfElse: {
                auto if_stmt = any_cast<const UHDM::if_else*>(stmt);
                if (if_stmt) {
                    if (!check_array_access(if_stmt->VpiCondition(), cur_depth + 1)) return false;
                    if (if_stmt->VpiStmt()) {
                        uhdm_trace("        IfElse statement body type: %d\n", if_stmt->VpiStmt()->VpiType());
                        if (!check_array_access(if_stmt->VpiStmt(), cur_depth + 1)) return false;
                    }
                    if (!check_array_access(if_stmt->VpiElseStmt(), cur_depth + 1)) return false;
                }
                break;
            }
            
            case vpiIf: {
                auto if_stmt = any_cast<const UHDM::if_stmt*>(stmt);
                if (if_stmt) {
                    uhdm_trace("        Found if statement\n");
                    if (!check_array_access(if_stmt->VpiCondition(), cur_depth + 1)) return false;
                    if (if_stmt->VpiStmt()) {
                        uhdm_trace("        If statement body type: %d\n", if_stmt->VpiStmt()->VpiType());
                        if (!check_array_access(if_stmt->VpiStmt(), cur_depth + 1)) return false;
                    } else {
                        uhdm_trace("        If statement has no body\n");
                    }
                }
                break;
            }
            
            case vpiCase: {
                auto case_stmt = any_cast<const UHDM::case_stmt*>(stmt);
                if (case_stmt) {
                    if (!check_array_access(case_stmt->VpiCondition(), cur_depth + 1)) return false;
                    if (case_stmt->Case_items()) {
                        for (auto item : *case_stmt->Case_items()) {
                            if (!check_array_access(item, cur_depth + 1)) return false;
                        }
                    }
                }
                break;
            }
            
            case vpiCaseItem: {
                auto case_item = any_cast<const UHDM::case_item*>(stmt);
                if (case_item) {
                    if (!check_array_access(case_item->Stmt(), cur_depth + 1)) return false;
                }
                break;
            }
            
            case vpiFor: {
                auto for_s = any_cast<const UHDM::for_stmt*>(stmt);
                if (for_s) {
                    // The loop variable is a compile-time index when its init
                    // value is constant (the importer unrolls the loop).
                    std::vector<std::string> added;
                    auto note_init = [&](const UHDM::any* st) {
                        if (!st || st->VpiType() != vpiAssignment) return;
                        auto as = any_cast<const UHDM::assignment*>(st);
                        if (!as || !as->Lhs()) return;
                        std::string nm = std::string(as->Lhs()->VpiName());
                        auto rhs = dynamic_cast<const UHDM::expr*>(as->Rhs());
                        if (!scanning_initial && !nm.empty() && rhs && is_constant_expr(rhs) && !loop_vars.count(nm)) {
                            loop_vars.insert(nm);
                            added.push_back(nm);
                        }
                    };
                    note_init(for_s->VpiForInitStmt());
                    if (for_s->VpiForInitStmts())
                        for (auto st : *for_s->VpiForInitStmts()) note_init(st);
                    bool ok = check_array_access(for_s->VpiStmt(), cur_depth + 1);
                    for (auto& nm : added) loop_vars.erase(nm);
                    if (!ok) return false;
                }
                break;
            }
            case vpiForeachStmt: {
                // A foreach loop var is a compile-time index like a for
                // loop's (the importer unrolls both).
                auto fe = any_cast<const UHDM::foreach_stmt*>(stmt);
                if (fe) {
                    std::vector<std::string> added;
                    if (fe->VpiLoopVars())
                        for (auto lv : *fe->VpiLoopVars()) {
                            if (!lv) continue;
                            std::string nm = std::string(lv->VpiName());
                            if (!scanning_initial && !nm.empty() && !loop_vars.count(nm)) {
                                loop_vars.insert(nm);
                                added.push_back(nm);
                            }
                        }
                    bool ok = check_array_access(fe->VpiStmt(), cur_depth + 1);
                    for (auto& nm : added) loop_vars.erase(nm);
                    if (!ok) return false;
                }
                break;
            }
            
            case vpiEventControl: {
                auto event_ctrl = any_cast<const event_control*>(stmt);
                if (event_ctrl) {
                    if (!check_array_access(event_ctrl->Stmt(), cur_depth + 1)) return false;
                }
                break;
            }
            
            case vpiOperation: {
                auto op = any_cast<const operation*>(stmt);
                if (op && op->Operands()) {
                    for (auto operand : *op->Operands()) {
                        if (!check_array_access(any_cast<const UHDM::expr*>(operand), cur_depth + 1)) return false;
                    }
                }
                break;
            }
            
            case vpiRefObj: {
                // Check if this reference involves array access
                auto ref = any_cast<const ref_obj*>(stmt);
                if (ref) {
                    // Check if it has a bit select child
                    if (ref->VpiType() == vpiBitSelect) {
                        if (!check_array_access(ref, cur_depth + 1)) return false;
                    }
                }
                break;
            }
            case vpiSysFuncCall:
            case vpiSysTaskCall: {
                // `initial $readmemh("f", mem);` LOADS the whole array, and
                // emit_initial_readmem can only fill a $mem (read_verilog
                // carries the load as a $meminit on one).  An array whose only
                // other access is a continuous `assign rd = mem[addr]` has no
                // process access at all, scored constant-indexed, became
                // per-element wires, and the load was dropped on the floor
                // ("Unsupported statement type in sync context: 56"; sv-tests
                // readmemh_task / readmemb_task).  Score the loaded array dynamic.
                auto tfc = dynamic_cast<const UHDM::tf_call*>(stmt);
                if (tfc) {
                    std::string nm = std::string(tfc->VpiName());
                    if ((nm == "$readmemh" || nm == "$readmemb") && tfc->Tf_call_args() &&
                        tfc->Tf_call_args()->size() >= 2) {
                        const any* tgt = (*tfc->Tf_call_args())[1];
                        if (tgt && tgt->VpiType() == vpiRefObj &&
                            std::string(any_cast<const ref_obj*>(tgt)->VpiName()) == array_name) {
                            uhdm_trace("UHDM: array '%s' is the target of %s -- a $mem\n",
                                       array_name.c_str(), nm.c_str());
                            return false;
                        }
                    }
                }
                break;
            }
        }
        
        return true;  // No non-constant access found
    };
    
    // Scan processes in the module scope AND recursively in every generate
    // scope.  A module-level array (e.g. prim_fifo_async's `storage`) is
    // frequently WRITTEN by an always_ff that lives inside a generate block
    // (`if (Depth>1) begin : g_storage_mux ... end`); scanning only the
    // module's own Process() vector misses that write entirely and wrongly
    // concludes the array is const-indexed → it degrades to per-element wires
    // and the dynamic write/read silently drop to X.
    //
    // Deliberately ONLY processes (not continuous assignments): the original
    // classifier never scanned cont_assigns, and doing so mis-flags an array
    // whose index is a compile-time-constant *function call* (mem2reg_test4's
    // `intermediate[depth2Index(1)]`) as non-constant, degrading a const-index
    // register file into a $memory.  A genuine clocked memory always has its
    // non-constant write in a process, which the process scan catches.
    std::function<bool(const UHDM::VectorOfprocess_stmt*,
                       const UHDM::VectorOfgen_scope_array*)> scan_scope =
        [&](const UHDM::VectorOfprocess_stmt* procs,
            const UHDM::VectorOfgen_scope_array* gsas) -> bool {
        if (procs) {
            for (auto proc : *procs) {
                if (proc->VpiType() == vpiAlways || proc->VpiType() == vpiAlwaysComb ||
                    proc->VpiType() == vpiAlwaysFF || proc->VpiType() == vpiInitial) {
                    auto always_proc = any_cast<const process_stmt*>(proc);
                    // An array CLEARED in the RESET ARM of an async-reset
                    // process (`always @(posedge clk or posedge rst) if (rst)
                    // begin fifo[0] <= 0; ... end else fifo[top] <= d;`,
                    // uart16550's uart_rfifo info array) cannot be a $mem:
                    // a memory has no asynchronous write, so the clears were
                    // dropped and the FIFO kept its contents through a reset
                    // (the miter's counterexample: a reset two cycles after
                    // the first push).  read_verilog and read_slang both expand
                    // such an array into per-element async-reset registers;
                    // report it constant-indexed so the callers do the same.
                    if (always_proc && always_proc->Stmt() &&
                        (proc->VpiType() == vpiAlways || proc->VpiType() == vpiAlwaysFF) &&
                        async_reset_arm_writes_array(always_proc->Stmt(), array_name)) {
                        uhdm_trace("UHDM: array '%s' is written in an async-reset arm -- registers, not a $mem\n",
                                   array_name.c_str());
                        scanning_initial = false;
                        return true;
                    }
                    scanning_initial = (proc->VpiType() == vpiInitial);
                    if (always_proc && always_proc->Stmt() &&
                        !check_array_access(always_proc->Stmt(), 1)) {
                        scanning_initial = false;
                        return false;  // Found non-constant access
                    }
                    scanning_initial = false;
                }
            }
        }
        if (gsas) {
            for (auto gsa : *gsas) {
                if (!gsa->Gen_scopes()) continue;
                for (auto gs : *gsa->Gen_scopes()) {
                    if (!scan_scope(gs->Process(), gs->Gen_scope_arrays()))
                        return false;
                }
            }
        }
        return true;
    };

    if (!scan_scope(uhdm_module->Process(), uhdm_module->Gen_scope_arrays())) {
        return false;  // Found non-constant access somewhere
    }
    {
        UHDM::VectorOfprocess_stmt extra;
        gen_region_extras(uhdm_module, &extra, nullptr);
        if (!scan_scope(&extra, nullptr)) return false;
    }

    if (mode_debug) {
        uhdm_trace("    Array %s has only constant index accesses\n", array_name.c_str());
    }

    return true;  // All accesses are constant
}

// TARGETED FIX: Check if a single net is a memory array (has both packed and unpacked dimensions)
// A 1-bit element unpacked array becomes a width-1 memory only when it is
// ONE-dimensional, accessed inside a clocked always block, and never used
// as a whole value: `logic a [1:0][2:0]` with per-element continuous
// assigns (2DUnpackedArray), `assign b = a` (array-copy) and
// `sel ? a3 : b3` (array_assign) must keep the per-element / single-wire
// handling that every wider array with the same usage gets through the
// callers' whole-array and comb-only vetoes -- those vetoes run AFTER this
// gate for nets, so the gate itself must stay narrow.
bool UhdmImporter::one_bit_array_is_memory(const std::string& name, int unpacked_dims) {
    if (unpacked_dims != 1) return false;
    if (whole_array_accessed_names.count(name)) return false;
    if (!clocked_access_arrays.count(name)) return false;
    return true;
}

bool UhdmImporter::is_memory_array(const UHDM::net* uhdm_net) {
    if (!uhdm_net) return false;
    
    // Skip if no typespec
    if (!uhdm_net->Typespec()) return false;
    
    auto ref_typespec = uhdm_net->Typespec();
    const UHDM::typespec* typespec = nullptr;
    
    if (ref_typespec && ref_typespec->Actual_typespec()) {
        typespec = ref_typespec->Actual_typespec();
    } else {
        return false;
    }

    // Unpacked array via array_typespec (typedef'd unpacked array, e.g.
    // `typedef logic [3:0] ram16x4_t[0:15]; ram16x4_t mem;`): the net carries
    // its unpacked dimension(s) in the array_typespec and its packed width in
    // the element typespec -> infer a memory.
    if (typespec->UhdmType() == uhdmarray_typespec) {
        if (mode_debug) {
            uhdm_trace("    Detected memory array: %s (logic_net with array_typespec)\n",
                std::string(uhdm_net->VpiName()).c_str());
        }
        return true;
    }

    // Check if typespec has both packed and unpacked dimensions
    if (typespec->UhdmType() == uhdmlogic_typespec) {
        auto logic_typespec = any_cast<const UHDM::logic_typespec*>(typespec);
        
        // Check for packed dimensions
        bool has_packed = logic_typespec->Ranges() && !logic_typespec->Ranges()->empty();
        
        // Check for unpacked dimensions on the net itself
        // Note: regular nets don't have unpacked dimensions - only array_nets do
        // So this case would be rare, but check if net has array indicators
        bool has_unpacked = false;
        
        if (has_packed && has_unpacked) {
            if (mode_debug) {
                uhdm_trace("    Detected memory array: %s (logic_net with both packed and unpacked dimensions)\n", 
                    std::string(uhdm_net->VpiName()).c_str());
            }
            return true;
        }
    }
    
    return false;
}

// TARGETED FIX: Check if an array_net is a memory array
bool UhdmImporter::is_memory_array(const UHDM::array_net* uhdm_array) {
    if (!uhdm_array) return false;
    
    // Array_net inherently has unpacked dimensions
    // Check if the underlying net has packed dimensions (bit width > 1)
    if (uhdm_array->Nets() && !uhdm_array->Nets()->empty()) {
        auto underlying_net = (*uhdm_array->Nets())[0];
        
        // Get the typespec to check for packed dimensions
        if (underlying_net->Typespec()) {
            auto ref_typespec = underlying_net->Typespec();
            const UHDM::typespec* typespec = nullptr;
            
            if (ref_typespec && ref_typespec->Actual_typespec()) {
                typespec = ref_typespec->Actual_typespec();
            } else {
                return false;
            }
            
            // Check for logic_typespec with ranges (packed dimensions)
            if (typespec->UhdmType() == uhdmlogic_typespec) {
                auto logic_typespec = any_cast<const UHDM::logic_typespec*>(typespec);
                if (logic_typespec->Ranges() && !logic_typespec->Ranges()->empty()) {
                    // This net has both packed (from typespec) and unpacked (from array_net) dimensions
                    if (mode_debug) {
                        uhdm_trace("    Detected memory array: %s (array_net with packed dimensions)\n", 
                            std::string(uhdm_array->VpiName()).c_str());
                    }
                    return true;
                }
                // A module-level `reg t [N-1:0]` elaborates as an array_net
                // (not an array_var), so this is the gate a 1-bit element
                // array actually reaches -- see the array_var overload for
                // the rationale (pcie_us_axi_dma_wr's op table).
                if (one_bit_array_is_memory(std::string(uhdm_array->VpiName()),
                                            uhdm_array->Ranges() ? (int)uhdm_array->Ranges()->size() : 0)) {
                    if (mode_debug)
                        uhdm_trace("    Detected memory array: %s (array_net with 1-bit element)\n",
                            std::string(uhdm_array->VpiName()).c_str());
                    return true;
                }
            }
        }
    }
    
    return false;
}

// TARGETED FIX: Check if an array_var is a memory array
bool UhdmImporter::is_memory_array(const UHDM::array_var* uhdm_array) {
    if (!uhdm_array) return false;
    
    // Array_var inherently has unpacked dimensions
    // Check if the underlying var has packed dimensions (bit width > 1)
    // The underlying logic_var is accessed through Reg()
    const UHDM::VectorOfvariables * underlying_var = uhdm_array->Variables();
    
    if (underlying_var && !underlying_var->empty()) {
        
        // Get the typespec to check for packed dimensions
        if (underlying_var->at(0)->Typespec()) {
            auto ref_typespec = underlying_var->at(0)->Typespec();
            const UHDM::typespec* typespec = nullptr;
            
            if (ref_typespec && ref_typespec->Actual_typespec()) {
                typespec = ref_typespec->Actual_typespec();
            }
            
            // Check for logic_typespec with ranges (packed dimensions)
            if (typespec && typespec->UhdmType() == uhdmlogic_typespec) {
                auto logic_typespec = any_cast<const UHDM::logic_typespec*>(typespec);
                if (logic_typespec->Ranges() && !logic_typespec->Ranges()->empty()) {
                    // This var has both packed (from typespec) and unpacked (from array_var) dimensions
                    if (mode_debug) {
                        uhdm_trace("    Detected memory array: %s (array_var with packed dimensions)\n",
                            std::string(uhdm_array->VpiName()).c_str());
                    }
                    return true;
                }
                // A ONE-BIT element array (`reg op_table_bubble_cycle [N-1:0]`,
                // verilog-pcie pcie_us_axi_dma_wr's op table) has no packed
                // range, so it was never a memory; its dynamic write in the
                // sync block then went through the per-element comb path and
                // came out as `en ? data : 'x` with NO flop (the write was
                // visible the same cycle and gone the next -- 260 co-sim
                // divergences, plus a logic loop).  read_slang keeps it as a
                // width-1 memory (`reg [0:0] x [7:0]`); so do we now.  A
                // constant-indexed one still becomes per-element registers
                // through has_only_constant_array_accesses.
                if (one_bit_array_is_memory(std::string(uhdm_array->VpiName()),
                                            uhdm_array->Ranges() ? (int)uhdm_array->Ranges()->size() : 0)) {
                    if (mode_debug)
                        uhdm_trace("    Detected memory array: %s (array_var with 1-bit element)\n",
                            std::string(uhdm_array->VpiName()).c_str());
                    return true;
                }
            }
            // A `bit [W-1:0] RAM [D-1:0]` element is a bit_typespec, not a
            // logic_typespec: the same packed shape, missed by the check
            // above.  cvw's ram1p1rwe / ram2p1r1wbe (`bit [WIDTH-1:0]
            // RAM[DEPTH-1:0]` in a generate arm) split into per-element
            // wires, the dynamic `RAM[addr] <= din` was lost and every
            // element read undriven (2816 / 69632 undriven nets).
            if (typespec && typespec->UhdmType() == uhdmbit_typespec) {
                auto bt = any_cast<const UHDM::bit_typespec*>(typespec);
                if (bt->Ranges() && !bt->Ranges()->empty()) {
                    if (mode_debug)
                        uhdm_trace("    Detected memory array: %s (array_var with bit-typed "
                            "packed element)\n", std::string(uhdm_array->VpiName()).c_str());
                    return true;
                }
            }
            // An ENUM element (`e_t arr [N]`) is a packed multi-bit element just
            // like `logic [W-1:0] arr [N]`, but its element typespec is an
            // enum_typespec, not a logic_typespec — so the logic-only check above
            // misses it and the array collapses to a single 1-bit wire (a
            // gen-scope enum array passed to a submodule port then reads
            // undriven: ibex_core's g_pmp.pmp_req_type/pmp_priv_lvl
            // `pmp_req_e/priv_lvl_e [PMPNumChan]`).  Treat a multi-bit enum
            // element the same way.
            if (typespec && typespec->UhdmType() == uhdmenum_typespec) {
                int ew = get_width(underlying_var->at(0), current_instance);
                if (ew > 1) {
                    if (mode_debug)
                        uhdm_trace("    Detected memory array: %s (array_var with enum "
                            "element, width=%d)\n",
                            std::string(uhdm_array->VpiName()).c_str(), ew);
                    return true;
                }
            }
        }
    }

    // Typedef'd unpacked array (`typedef logic [3:0] ram16x4_t[0:15]; ram16x4_t mem;`):
    // the array_var has no underlying Variables(); its unpacked range and packed
    // element type both live on the array_typespec.  Treat as a memory when the
    // element typespec carries a packed dimension.
    if (uhdm_array->Typespec() && uhdm_array->Typespec()->Actual_typespec() &&
        uhdm_array->Typespec()->Actual_typespec()->UhdmType() == uhdmarray_typespec) {
        auto ats = any_cast<const UHDM::array_typespec*>(uhdm_array->Typespec()->Actual_typespec());
        if (ats->Elem_typespec() && ats->Elem_typespec()->Actual_typespec()) {
            auto elem = ats->Elem_typespec()->Actual_typespec();
            if (elem->UhdmType() == uhdmlogic_typespec) {
                auto lt = any_cast<const UHDM::logic_typespec*>(elem);
                if (lt->Ranges() && !lt->Ranges()->empty()) {
                    if (mode_debug) {
                        uhdm_trace("    Detected memory array: %s (array_var with array_typespec)\n",
                            std::string(uhdm_array->VpiName()).c_str());
                    }
                    return true;
                }
            } else if (elem->UhdmType() == uhdmbit_typespec) {
                // bit-typed packed element (see above)
                auto bt = any_cast<const UHDM::bit_typespec*>(elem);
                if (bt->Ranges() && !bt->Ranges()->empty()) return true;
            }
        }
    }

    return false;
}


// Helper function to evaluate expressions with variable substitution
RTLIL::SigSpec UhdmImporter::evaluate_expression_with_vars(const expr* expr, 
                                                           const std::map<std::string, uint64_t>& vars,
                                                           const std::string& loop_var_name,
                                                           int64_t loop_index) {
    if (!expr) return RTLIL::SigSpec();
    
    switch (expr->VpiType()) {
        case vpiConstant:
            return import_constant(any_cast<const constant*>(expr));
            
        case vpiRefVar:
        case vpiRefObj: {
            std::string var_name;
            if (expr->VpiType() == vpiRefVar) {
                var_name = any_cast<const ref_var*>(expr)->VpiName();
            } else {
                var_name = any_cast<const ref_obj*>(expr)->VpiName();
            }
            
            // Check if this is the loop variable
            if (var_name == loop_var_name) {
                return RTLIL::SigSpec(RTLIL::Const(loop_index, 32));
            }
            
            // Check if this is a tracked variable
            auto it = vars.find(var_name);
            if (it != vars.end()) {
                return RTLIL::SigSpec(RTLIL::Const(it->second, 32));
            }
            
            // Otherwise try normal import
            return import_expression(expr);
        }
        
        case vpiOperation: {
            const operation* op = any_cast<const operation*>(expr);
            int op_type = op->VpiOpType();
            
            if (!op->Operands() || op->Operands()->empty()) {
                return RTLIL::SigSpec();
            }
            
            // Evaluate operands
            std::vector<RTLIL::SigSpec> operands;
            for (auto operand : *op->Operands()) {
                operands.push_back(evaluate_expression_with_vars(any_cast<const UHDM::expr*>(operand), vars, loop_var_name, loop_index));
            }
            
            // Perform operation if all operands are constant.  An EMPTY operand
            // (an unhandled sub-expression that returned no SigSpec) must count
            // as non-const — otherwise `as_int()` reads it as 0 and silently
            // corrupts the result (e.g. `PRIME*(i*2+1)` with `i*2+1` unhandled
            // became `PRIME*0`).
            bool all_const = true;
            for (const auto& operand : operands) {
                if (operand.empty() || !operand.is_fully_const()) {
                    all_const = false;
                    break;
                }
            }

            if (!all_const) {
                return RTLIL::SigSpec();
            }

            // For `*`, `+`, `-` the SV self-determined result width is the max
            // of the operand widths (LRM §11.6.1).  Truncate to that so a value
            // assigned to a wider word zero-extends — matching how
            // import_expression computes the same expression elsewhere (e.g. the
            // `expect_val` wire in arch/*/meminit.v).  Without it the ROM word
            // (full product) and the comparison value (truncated) disagree.
            auto arith_width = [&]() -> int {
                int w = 0;
                for (const auto& o : operands) w = std::max(w, o.size());
                return w > 0 ? w : 32;
            };

            // Evaluate constant operations
            switch (op_type) {
                // TODO: support all op types
                case vpiMultOp:
                    if (operands.size() == 2) {
                        uint64_t a = (uint32_t)operands[0].as_const().as_int();
                        uint64_t b = (uint32_t)operands[1].as_const().as_int();
                        return RTLIL::SigSpec(RTLIL::Const((a * b) & 0xFFFFFFFFFFFFFFFFull,
                                                           arith_width()));
                    }
                    break;

                case vpiAddOp:
                    if (operands.size() == 2)
                        return RTLIL::SigSpec(RTLIL::Const(
                            (uint64_t)(uint32_t)operands[0].as_const().as_int() +
                            (uint64_t)(uint32_t)operands[1].as_const().as_int(),
                            arith_width()));
                    break;

                case vpiSubOp:
                    if (operands.size() == 2)
                        return RTLIL::SigSpec(RTLIL::Const(
                            (uint64_t)(uint32_t)operands[0].as_const().as_int() -
                            (uint64_t)(uint32_t)operands[1].as_const().as_int(),
                            arith_width()));
                    break;
                    
                case vpiBitXorOp: // 30
                    if (operands.size() == 2) {
                        uint32_t a = operands[0].as_const().as_int() & 0xFFFFFFFF;
                        uint32_t b = operands[1].as_const().as_int() & 0xFFFFFFFF;
                        return RTLIL::SigSpec(RTLIL::Const(a ^ b, 32));
                    }
                    break;
                    
                case vpiLShiftOp:
                    if (operands.size() == 2) {
                        uint32_t a = operands[0].as_const().as_int() & 0xFFFFFFFF;
                        uint32_t b = operands[1].as_const().as_int() & 0xFFFFFFFF;
                        return RTLIL::SigSpec(RTLIL::Const(a << b, 32));
                    }
                    break;
                    
                case vpiRShiftOp:
                    if (operands.size() == 2) {
                        uint32_t a = operands[0].as_const().as_int() & 0xFFFFFFFF;
                        uint32_t b = operands[1].as_const().as_int() & 0xFFFFFFFF;
                        return RTLIL::SigSpec(RTLIL::Const(a >> b, 32));
                    }
                    break;
            }
            break;
        }
        
        default:
            // Fall back to regular import
            return import_expression(expr);
    }
    
    return RTLIL::SigSpec();
}

YOSYS_NAMESPACE_END
YOSYS_NAMESPACE_BEGIN
// A dead loop variable (loop_var_dead) is never written by its loops any
// more, but other paths still name it: a block-local `integer i` gets a hold
// default `$0\\...i = ...i` from the block-local setup, which then READ the
// undriven variable, and the declared wire itself stayed behind, neither
// driven nor used.  Drop every process action that writes only such a
// variable (or its `$N\\` temps), then every one of those wires that nothing
// references any more.
// A write whose target resolved to no signal at all -- a constant index
// outside its dimension (`a[0][5]` on `logic [1:0][3:0]`) imports the target
// as X, so the action reads `assign 1'x 1'1` -- does nothing (LRM 7.4.5).
// Drop such actions: yosys `check` counts a constant target as a driver in
// conflict with a constant, and checkrtl's sweep had to list
// packed_inner_index_oor as a yosys-only multidriven finding.
void UhdmImporter::drop_constant_target_actions()
{
    std::function<void(RTLIL::CaseRule*)> scrub = [&](RTLIL::CaseRule* cr) {
        auto& acts = cr->actions;
        acts.erase(std::remove_if(acts.begin(), acts.end(),
                       [](const RTLIL::SigSig& a) {
                           return a.first.size() > 0 && a.first.is_fully_const();
                       }),
                   acts.end());
        for (auto* sw : cr->switches)
            for (auto* c : sw->cases) scrub(c);
    };
    for (auto* mod : design->modules())
        for (auto& pr : mod->processes) {
            scrub(&pr.second->root_case);
            for (auto* sy : pr.second->syncs) {
                auto& acts = sy->actions;
                acts.erase(std::remove_if(acts.begin(), acts.end(),
                               [](const RTLIL::SigSig& a) {
                                   return a.first.size() > 0 && a.first.is_fully_const();
                               }),
                           acts.end());
            }
        }
}

void UhdmImporter::finalize_dead_loop_vars()
{
    for (auto* mod : design->modules()) {
        auto dit = dead_loop_vars_.find(mod);
        if (dit == dead_loop_vars_.end()) continue;
        const std::set<std::string>& names = dit->second;
        auto var_of = [&](const std::string& wn) -> bool {
            std::string n = wn;
            if (n.size() > 2 && n[0] == '$') {             // `$0\<name>`
                size_t k = 1;
                while (k < n.size() && isdigit((unsigned char)n[k])) k++;
                if (k > 1 && k < n.size() && n[k] == '\\') n = n.substr(k + 1);
            }
            if (!n.empty() && n[0] == '\\') n = n.substr(1);
            // An inlined function's own locals (`<fn>$func$<file>:<line>$<id>.i`)
            // are not the module's loop variable, whatever their name: the
            // function's `for (int i ...)` still needs every write.  Matching
            // them by the `.<name>` suffix dropped the writes of RSD
            // TreeLRU_CalcUpdatedState's `i`, so DCacheArray's second port
            // read a stale LRU state (98 co-simulated cycles, slang clean).
            if (n.find("$func$") != std::string::npos) return false;
            // a later process's same-named block-local is `<name>$<epoch>`
            if (size_t d = n.rfind('$'); d != std::string::npos && d + 1 < n.size() &&
                    std::all_of(n.begin() + d + 1, n.end(),
                                [](char c) { return isdigit((unsigned char)c); }))
                n = n.substr(0, d);
            for (auto& nm : names) {
                if (n == nm) return true;
                if (n.size() > nm.size() + 1 && n.compare(n.size() - nm.size(), nm.size(), nm) == 0 &&
                    n[n.size() - nm.size() - 1] == '.')
                    return true;
            }
            return false;
        };
        pool<RTLIL::Wire*> dead;
        for (auto* w : mod->wires())
            if (!w->port_id && var_of(w->name.str())) dead.insert(w);
        if (dead.empty()) continue;
        auto only_dead = [&](const RTLIL::SigSpec& sig) {
            if (sig.empty()) return false;
            for (auto& ch : sig.chunks())
                if (!ch.wire || !dead.count(ch.wire)) return false;
            return true;
        };
        std::function<void(RTLIL::CaseRule*)> prune = [&](RTLIL::CaseRule* c) {
            auto& acts = c->actions;
            acts.erase(std::remove_if(acts.begin(), acts.end(),
                           [&](const RTLIL::SigSig& a) { return only_dead(a.first); }),
                       acts.end());
            for (auto* sw : c->switches)
                for (auto* cc : sw->cases) prune(cc);
        };
        for (auto& pit : mod->processes) {
            prune(&pit.second->root_case);
            for (auto* sync : pit.second->syncs) {
                auto& acts = sync->actions;
                acts.erase(std::remove_if(acts.begin(), acts.end(),
                               [&](const RTLIL::SigSig& a) { return only_dead(a.first); }),
                           acts.end());
            }
        }
        // What still references them?
        pool<RTLIL::Wire*> used;
        auto mark = [&](const RTLIL::SigSpec& sig) {
            for (auto& ch : sig.chunks()) if (ch.wire && dead.count(ch.wire)) used.insert(ch.wire);
        };
        for (auto& conn : mod->connections()) { mark(conn.first); mark(conn.second); }
        for (auto* cell : mod->cells())
            for (auto& [port, sig] : cell->connections()) mark(sig);
        std::function<void(RTLIL::CaseRule*)> scan = [&](RTLIL::CaseRule* c) {
            for (auto& a : c->actions) { mark(a.first); mark(a.second); }
            for (auto& cmp : c->compare) mark(cmp);
            for (auto* sw : c->switches) {
                mark(sw->signal);
                for (auto* cc : sw->cases) scan(cc);
            }
        };
        for (auto& pit : mod->processes) {
            scan(&pit.second->root_case);
            for (auto* sync : pit.second->syncs) {
                mark(sync->signal);
                for (auto& a : sync->actions) { mark(a.first); mark(a.second); }
                for (auto& mw : sync->mem_write_actions) {
                    mark(mw.address); mark(mw.data); mark(mw.enable);
                }
            }
        }
        pool<RTLIL::Wire*> drop;
        for (auto* w : dead)
            if (!used.count(w)) drop.insert(w);
        if (!drop.empty()) {
            if (mode_debug)
                for (auto* w : drop) log("  dropping dead loop variable wire %s\n", log_id(w->name));
            mod->remove(drop);
        }
    }
    dead_loop_vars_.clear();
}
YOSYS_NAMESPACE_END
