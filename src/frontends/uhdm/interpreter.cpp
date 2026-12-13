#include <bitset>
#include <climits>
/*
 * Statement interpreter for UHDM initial blocks
 * 
 * This interpreter executes SystemVerilog statements at compile time
 * to handle complex initialization patterns like those in forgen01.v
 */

#include "uhdm2rtlil.h"
#include <uhdm/uhdm.h>
#include <uhdm/break_stmt.h>
#include <uhdm/continue_stmt.h>
#include <limits>

YOSYS_NAMESPACE_BEGIN

using namespace UHDM;

// Evaluate an expression to an integer value
// An operand that is one bit wide: a 1-bit constant (VHDL true / '1') or a
// relation / logical operation, whose value is a boolean.
static bool interp_one_bit_operand(const any* e) {
    if (auto c = any_cast<const constant*>(e)) return c->VpiSize() == 1;
    if (auto o = any_cast<const operation*>(e)) {
        switch (o->VpiOpType()) {
            case vpiEqOp: case vpiNeqOp: case vpiLtOp: case vpiLeOp:
            case vpiGtOp: case vpiGeOp: case vpiLogAndOp: case vpiLogOrOp:
            case vpiNotOp:
                return true;
            default:
                return false;
        }
    }
    return false;
}

int64_t UhdmImporter::evaluate_expression(const any* expr, 
                                         std::map<std::string, int64_t>& variables,
                                         std::map<std::string, std::vector<int64_t>>& arrays) {
    if (!expr) return 0;
    
    int expr_type = expr->UhdmType();
    
    switch (expr_type) {
        case uhdmconstant: {
            const constant* c = any_cast<const constant*>(expr);
            // Unbased unsized fill constants ('0, '1, 'x, 'z) have vpiSize == -1.
            // '1 means "fill all bits with 1" — return -1LL (all-ones in two's
            // complement) so that RTLIL::Const((int32_t)value, wire->width) in
            // import_initial_interpreted produces the correct all-ones constant
            // (e.g. 4'b1111 for a 4-bit field) instead of zero-extending to 4'b0001.
            if (c->VpiSize() == -1) {
                std::string cval = std::string(c->VpiValue());
                if (cval == "BIN:1") return -1LL;   // '1 → all-ones
                if (cval == "BIN:0") return 0LL;    // '0 → all-zeros
                // 'x and 'z are undefined; treat as 0 for integer evaluation
            }
            RTLIL::SigSpec val = import_constant(c);
            if (val.is_fully_const()) {
                return val.as_const().as_int();
            }
            return 0;
        }
        
        case uhdmref_obj: {
            const ref_obj* ref = any_cast<const ref_obj*>(expr);
            std::string name = std::string(ref->VpiName());

            auto it = variables.find(name);
            if (it != variables.end()) {
                return it->second;
            }

            // Fallback: try gen-scope hierarchical name (e.g., "gen.x" for bare "x")
            std::string gen_scope = get_current_gen_scope();
            if (!gen_scope.empty()) {
                std::string hier_name = gen_scope + "." + name;
                auto it2 = variables.find(hier_name);
                if (it2 != variables.end()) {
                    return it2->second;
                }
            }

            // A PARAMETER (`initial if (OPT_INITIAL) q = 0;`, `r = RESET_VALUE`):
            // the instance's own value first -- it lives in
            // module->parameter_default_values, and an override is not in the
            // UHDM parameter's VpiValue -- then the declaration's value.  Until
            // this a parameter read 0 here, so a parameter-guarded `if` took the
            // wrong arm and a parameter on the right-hand side initialised to 0.
            if (const any* actual = ref->Actual_group()) {
                if (actual->UhdmType() == uhdmparameter) {
                    RTLIL::IdString pid = uid(RTLIL::escape_id(name));
                    if (module && module->parameter_default_values.count(pid) &&
                        module->parameter_default_values.at(pid).size() > 0) {
                        return module->parameter_default_values.at(pid).as_int();
                    }
                    auto param = any_cast<const parameter*>(actual);
                    if (param && !param->VpiValue().empty()) {
                        RTLIL::Const c = extract_const_from_value(std::string(param->VpiValue()));
                        if (c.size() > 0) return c.as_int();
                    }
                } else if (actual->UhdmType() == uhdmenum_const) {
                    auto ec = any_cast<const enum_const*>(actual);
                    if (ec && !ec->VpiValue().empty()) {
                        RTLIL::Const c = extract_const_from_value(std::string(ec->VpiValue()));
                        if (c.size() > 0) return c.as_int();
                    }
                }
            }

            {
                int64_t mv = 0;
                if (interp_module_value(name, -1, mv)) return mv;
            }
            return 0;
        }

        case uhdmhier_path: {
            const hier_path* hp = any_cast<const hier_path*>(expr);
            std::string name = std::string(hp->VpiName());

            auto it = variables.find(name);
            if (it != variables.end()) {
                return it->second;
            }

            log_warning("Unknown hier_path variable '%s' in expression\n", name.c_str());
            return 0;
        }
        
        case uhdmoperation: {
            const operation* op = any_cast<const operation*>(expr);
            int op_type = op->VpiOpType();
            
            if (!op->Operands() || op->Operands()->empty()) {
                return 0;
            }
            
            const VectorOfany& operands = *op->Operands();
            
            switch (op_type) {
                case vpiAddOp: {
                    if (operands.size() >= 2) {
                        int64_t a = evaluate_expression(operands[0], variables, arrays);
                        int64_t b = evaluate_expression(operands[1], variables, arrays);
                        return a + b;
                    }
                    break;
                }
                
                case vpiSubOp: {
                    if (operands.size() >= 2) {
                        int64_t a = evaluate_expression(operands[0], variables, arrays);
                        int64_t b = evaluate_expression(operands[1], variables, arrays);
                        return a - b;
                    }
                    break;
                }
                
                case vpiMultOp: {
                    if (operands.size() >= 2) {
                        int64_t a = evaluate_expression(operands[0], variables, arrays);
                        int64_t b = evaluate_expression(operands[1], variables, arrays);
                        return a * b;
                    }
                    break;
                }
                
                case vpiDivOp: {
                    if (operands.size() >= 2) {
                        int64_t a = evaluate_expression(operands[0], variables, arrays);
                        int64_t b = evaluate_expression(operands[1], variables, arrays);
                        if (b != 0) {
                            return a / b;
                        }
                    }
                    break;
                }
                
                case vpiModOp: {
                    if (operands.size() >= 2) {
                        int64_t a = evaluate_expression(operands[0], variables, arrays);
                        int64_t b = evaluate_expression(operands[1], variables, arrays);
                        if (b != 0) {
                            return a % b;
                        }
                    }
                    break;
                }
                
                case vpiEqOp: {
                    if (operands.size() >= 2) {
                        int64_t a = evaluate_expression(operands[0], variables, arrays);
                        int64_t b = evaluate_expression(operands[1], variables, arrays);
                        return (a == b) ? 1 : 0;
                    }
                    break;
                }
                
                case vpiNeqOp: {
                    if (operands.size() >= 2) {
                        int64_t a = evaluate_expression(operands[0], variables, arrays);
                        int64_t b = evaluate_expression(operands[1], variables, arrays);
                        return (a != b) ? 1 : 0;
                    }
                    break;
                }
                
                case vpiLtOp: {
                    if (operands.size() >= 2) {
                        int64_t a = evaluate_expression(operands[0], variables, arrays);
                        int64_t b = evaluate_expression(operands[1], variables, arrays);
                        return (a < b) ? 1 : 0;
                    }
                    break;
                }
                
                case vpiLeOp: {
                    if (operands.size() >= 2) {
                        int64_t a = evaluate_expression(operands[0], variables, arrays);
                        int64_t b = evaluate_expression(operands[1], variables, arrays);
                        return (a <= b) ? 1 : 0;
                    }
                    break;
                }
                
                case vpiGtOp: {
                    if (operands.size() >= 2) {
                        int64_t a = evaluate_expression(operands[0], variables, arrays);
                        int64_t b = evaluate_expression(operands[1], variables, arrays);
                        return (a > b) ? 1 : 0;
                    }
                    break;
                }
                
                case vpiGeOp: {
                    if (operands.size() >= 2) {
                        int64_t a = evaluate_expression(operands[0], variables, arrays);
                        int64_t b = evaluate_expression(operands[1], variables, arrays);
                        return (a >= b) ? 1 : 0;
                    }
                    break;
                }
                
                case vpiLogAndOp: {
                    if (operands.size() >= 2) {
                        // Short-circuit: the right operand may not even be
                        // evaluable (an out-of-range index, a function that
                        // never returns in reasonable time).
                        int64_t a = evaluate_expression(operands[0], variables, arrays);
                        if (!a) return 0;
                        int64_t b = evaluate_expression(operands[1], variables, arrays);
                        return (a && b) ? 1 : 0;
                    }
                    break;
                }
                
                case vpiLogOrOp: {
                    if (operands.size() >= 2) {
                        int64_t a = evaluate_expression(operands[0], variables, arrays);
                        if (a) return 1;
                        int64_t b = evaluate_expression(operands[1], variables, arrays);
                        return (a || b) ? 1 : 0;
                    }
                    break;
                }
                
                case vpiBitNegOp: { // Bitwise negation (~)
                    if (operands.size() >= 1) {
                        int64_t a = evaluate_expression(operands[0], variables, arrays);
                        return ~a;
                    }
                    break;
                }

                case vpiPowerOp: { // Arithmetic power (2 ** x)
                    if (operands.size() >= 2) {
                        int64_t base = evaluate_expression(operands[0], variables, arrays);
                        int64_t exp = evaluate_expression(operands[1], variables, arrays);
                        int64_t result = 1;
                        for (int64_t i = 0; i < exp; i++) {
                            result *= base;
                        }
                        return result;
                    }
                    break;
                }

                case vpiLShiftOp: { // Left shift
                    if (operands.size() >= 2) {
                        int64_t a = evaluate_expression(operands[0], variables, arrays);
                        int64_t b = evaluate_expression(operands[1], variables, arrays);
                        return a << b;
                    }
                    break;
                }

                case vpiRShiftOp: { // Right shift
                    if (operands.size() >= 2) {
                        int64_t a = evaluate_expression(operands[0], variables, arrays);
                        int64_t b = evaluate_expression(operands[1], variables, arrays);
                        return a >> b;
                    }
                    break;
                }

                case vpiBitAndOp: { // Bitwise AND
                    if (operands.size() >= 2) {
                        int64_t a = evaluate_expression(operands[0], variables, arrays);
                        // 0 and x is 0 at any width.  VHDL's `and` on bit and
                        // boolean short-circuits (LRM 9.2.2), and the right
                        // operand may not be evaluable (NvcRegress issue338).
                        if (a == 0) return 0;
                        int64_t b = evaluate_expression(operands[1], variables, arrays);
                        return a & b;
                    }
                    break;
                }

                case vpiBitOrOp: { // Bitwise OR
                    if (operands.size() >= 2) {
                        int64_t a = evaluate_expression(operands[0], variables, arrays);
                        // 1 or x is 1 when the left operand is one bit (VHDL's
                        // short-circuit `or` on bit and boolean).
                        if (a == 1 && interp_one_bit_operand(operands[0])) return 1;
                        int64_t b = evaluate_expression(operands[1], variables, arrays);
                        return a | b;
                    }
                    break;
                }

                case vpiBitXorOp: { // Bitwise XOR
                    if (operands.size() >= 2) {
                        int64_t a = evaluate_expression(operands[0], variables, arrays);
                        int64_t b = evaluate_expression(operands[1], variables, arrays);
                        return a ^ b;
                    }
                    break;
                }

                // `i++` / `++i` / `i--` / `--i`: the post forms yield the old
                // value, the pre forms the new one.  Only `i++` was handled, so
                // `for (foo = 1; foo < 10; ++foo)` never advanced and the block
                // was dropped at the iteration budget (Icarus ivtest program2).
                case vpiPostIncOp: case vpiPreIncOp:
                case vpiPostDecOp: case vpiPreDecOp: {
                    if (operands.size() >= 1) {
                        if (operands[0]->UhdmType() == uhdmref_obj) {
                            const ref_obj* ref = any_cast<const ref_obj*>(operands[0]);
                            std::string name = std::string(ref->VpiName());
                            // Resolve to gen-scope name if short name not found
                            if (variables.find(name) == variables.end()) {
                                std::string gen_scope = get_current_gen_scope();
                                if (!gen_scope.empty()) {
                                    std::string hier = gen_scope + "." + name;
                                    if (variables.find(hier) != variables.end())
                                        name = hier;
                                }
                            }
                            int64_t old_val = variables[name];
                            const bool inc = op_type == vpiPostIncOp || op_type == vpiPreIncOp;
                            const int64_t new_val = inc ? old_val + 1 : old_val - 1;
                            variables[name] = new_val;
                            return (op_type == vpiPostIncOp || op_type == vpiPostDecOp) ? old_val : new_val;
                        }
                    }
                    break;
                }
                
                default:
                    warn_once(stringf("Unsupported operation type %d in expression evaluation\n", op_type));
                    break;
            }
            break;
        }
        
        case uhdmbit_select: {
            const bit_select* bs = any_cast<const bit_select*>(expr);
            std::string array_name = std::string(bs->VpiName());
            
            if (bs->VpiIndex()) {
                int64_t index = evaluate_expression(bs->VpiIndex(), variables, arrays);
                
                auto it = arrays.find(array_name);
                if (it != arrays.end()) {
                    if (index >= 0 && index < (int64_t)it->second.size()) {
                        return it->second[index];
                    }
                } else if (!variables.count(array_name)) {
                    int64_t mv = 0;
                    if (interp_module_value(array_name, index, mv)) return mv;
                }
            }
            break;
        }
        
        case uhdmfunc_call: {
            // Handle user function calls by evaluating via import_expression,
            // with the interpreter's variables as the values of their names:
            // without them `to_unsigned(count + x, 8)` read two unknown
            // signals and the call folded to nothing.
            std::map<std::string, RTLIL::SigSpec> var_values;
            for (auto& [n, v] : variables) {
                const bool fits32 = v >= INT32_MIN && v <= INT32_MAX;
                var_values[n] = fits32 ? RTLIL::SigSpec(RTLIL::Const((int)v, 32))
                                       : RTLIL::SigSpec(RTLIL::Const::from_string(
                                             std::bitset<64>((uint64_t)v).to_string()));
            }
            // Everything here is a value: fold, never build cells.
            const bool saved_fcf = force_const_fold;
            force_const_fold = true;
            RTLIL::SigSpec result = import_expression(any_cast<const UHDM::expr*>(expr), &var_values);
            force_const_fold = saved_fcf;
            if (result.is_fully_const()) {
                return result.as_const().as_int();
            }
            log_warning("Function call in interpreter did not resolve to constant\n");
            return 0;
        }

        case uhdmsys_func_call: {
            // Handle system function calls ($floor, $ceil, etc.)
            RTLIL::SigSpec result = import_expression(any_cast<const UHDM::expr*>(expr));
            if (result.is_fully_const()) {
                return result.as_const().as_int();
            }
            warn_once("System function call in interpreter did not resolve to constant\n");
            return 0;
        }

        case uhdmpart_select: {
            // Handle part selects like OUTPUT[15:8]
            RTLIL::SigSpec result = import_expression(any_cast<const UHDM::expr*>(expr));
            if (result.is_fully_const()) {
                return result.as_const().as_int();
            }
            return 0;
        }

        default:
            log_warning("Unsupported expression type %d\n", expr_type);
            break;
    }

    return 0;
}

// Interpret a statement
// A `for`/loop control variable can be declared with any of the 2-state /
// 4-state integer types — `int` (int_var), `integer` (integer_var), `byte`,
// `shortint`, `longint`.  Code paths that only recognised `integer_var` missed
// `for (int i = ...)` (the most common form), so the loop var wasn't tracked /
// reset and the loop misbehaved on re-entry.
static inline bool is_integer_var_type(int t) {
    return t == UHDM::uhdmint_var || t == UHDM::uhdminteger_var ||
           t == UHDM::uhdmshort_int_var || t == UHDM::uhdmlong_int_var ||
           t == UHDM::uhdmbyte_var;
}

bool UhdmImporter::interp_module_value(const std::string& name, int64_t index,
                                       int64_t& out) {
    if (!module || name.empty()) return false;
    RTLIL::Wire* w = nullptr;
    std::string gen_scope = get_current_gen_scope();
    auto lookup = [&](const std::string& n) -> RTLIL::Wire* {
        if (!gen_scope.empty()) {
            auto it = name_map.find(gen_scope + "." + n);
            if (it != name_map.end()) return it->second;
        }
        auto it = name_map.find(n);
        if (it != name_map.end()) return it->second;
        return module->wire(uid(RTLIL::escape_id(n)));
    };
    int bit = -1;
    if (index >= 0) {
        // An element wire `\name[i]`, or bit i of a vector.
        w = lookup(name + "[" + std::to_string(index) + "]");
        if (!w) {
            w = lookup(name);
            if (!w) return false;
            bit = w->upto ? (w->start_offset + w->width - 1 - (int)index)
                          : ((int)index - w->start_offset);
            if (bit < 0 || bit >= w->width) return false;
        }
    } else {
        w = lookup(name);
    }
    if (!w || w->width > 64) return false;
    RTLIL::SigSpec sig = bit >= 0 ? RTLIL::SigSpec(w, bit, 1) : RTLIL::SigSpec(w);
    RTLIL::Const val;
    auto ia = w->attributes.find(ID::init);
    if (ia != w->attributes.end()) {
        RTLIL::Const c = ia->second;
        val = bit >= 0 ? c.extract(bit, 1) : c;
    } else {
        if (!interp_ce_) interp_ce_.reset(new ConstEval(module));
        interp_ce_->clear();
        if (!interp_ce_->eval(sig)) return false;
        val = sig.as_const();
    }
    if (!val.is_fully_def()) return false;
    bool sgn = bit < 0 && w->is_signed;
    out = sgn && val.size() > 0 && val.size() < 64 && val.back() == RTLIL::State::S1
          ? (int64_t)(val.as_int(true)) : (int64_t)val.as_int(false);
    if (val.size() > 32) {
        uint64_t u = 0;
        for (int i = val.size() - 1; i >= 0; i--) u = (u << 1) | (val[i] == RTLIL::State::S1);
        out = (int64_t)u;
    }
    return true;
}

void UhdmImporter::interpret_statement(const any* stmt,
                                      std::map<std::string, int64_t>& variables,
                                      std::map<std::string, std::vector<int64_t>>& arrays,
                                      bool& break_flag, bool& continue_flag) {
    if (!stmt) return;
    // Statement budget per initial block (see interp_budget_exceeded_):
    // once spent, every further statement is a no-op so the enclosing loops
    // unwind quickly, and import_initial discards the whole block.
    if (interp_budget_exceeded_) return;
    if (++interp_steps_ > kInterpStepBudget) {
        interp_budget_exceeded_ = true;
        return;
    }

    int stmt_type = stmt->UhdmType();
    
    switch (stmt_type) {
        case uhdmassignment: {
            const assignment* assign = any_cast<const assignment*>(stmt);

            if (assign->Lhs() && assign->Rhs()) {
                int64_t rhs_value = evaluate_expression(assign->Rhs(), variables, arrays);

                // Resolve LHS variable name
                std::string lhs_name;
                bool is_array = false;
                int64_t array_index = 0;
                int lhs_type = assign->Lhs()->UhdmType();

                if (lhs_type == uhdmref_obj) {
                    const ref_obj* ref = any_cast<const ref_obj*>(assign->Lhs());
                    lhs_name = std::string(ref->VpiName());
                } else if (lhs_type == uhdmref_var) {
                    const ref_var* ref = any_cast<const ref_var*>(assign->Lhs());
                    lhs_name = std::string(ref->VpiName());
                } else if (is_integer_var_type(lhs_type)) {
                    // For-loop variable declarations (e.g. `for (int x = ...)`
                    // or `integer`/`byte`/`shortint`/`longint`).
                    lhs_name = std::string(any_cast<const UHDM::variables*>(assign->Lhs())->VpiName());
                } else if (lhs_type == uhdmhier_path) {
                    // Hierarchical path (e.g., gen.x)
                    const hier_path* hp = any_cast<const hier_path*>(assign->Lhs());
                    lhs_name = std::string(hp->VpiName());
                } else if (lhs_type == uhdmbit_select) {
                    const bit_select* bs = any_cast<const bit_select*>(assign->Lhs());
                    lhs_name = std::string(bs->VpiName());
                    is_array = true;
                    if (bs->VpiIndex()) {
                        array_index = evaluate_expression(bs->VpiIndex(), variables, arrays);
                    }
                }

                if (!lhs_name.empty()) {
                    // Handle compound assignments (+=, -=, *=, etc.)
                    // vpiOpType 82 = simple assignment, 0 = unset
                    int op_type = assign->VpiOpType();
                    if (op_type != 82 && op_type != 0) {
                        // Read current LHS value
                        int64_t current_val = 0;
                        if (is_array) {
                            auto ait = arrays.find(lhs_name);
                            if (ait != arrays.end() && array_index >= 0 &&
                                array_index < (int64_t)ait->second.size()) {
                                current_val = ait->second[array_index];
                            }
                        } else {
                            auto vit = variables.find(lhs_name);
                            if (vit != variables.end()) {
                                current_val = vit->second;
                            } else {
                                // Try gen-scope fallback for bare name
                                std::string gen_scope = get_current_gen_scope();
                                if (!gen_scope.empty()) {
                                    std::string hier = gen_scope + "." + lhs_name;
                                    auto vit2 = variables.find(hier);
                                    if (vit2 != variables.end()) {
                                        current_val = vit2->second;
                                        lhs_name = hier; // Use the resolved name
                                    }
                                }
                            }
                        }

                        // Apply the compound operation
                        switch (op_type) {
                            case vpiAddOp: rhs_value = current_val + rhs_value; break;
                            case vpiSubOp: rhs_value = current_val - rhs_value; break;
                            case vpiMultOp: rhs_value = current_val * rhs_value; break;
                            case vpiDivOp: if (rhs_value != 0) rhs_value = current_val / rhs_value; break;
                            case vpiModOp: if (rhs_value != 0) rhs_value = current_val % rhs_value; break;
                            case vpiLShiftOp:
                            case vpiArithLShiftOp: rhs_value = current_val << rhs_value; break;
                            case vpiRShiftOp: rhs_value = current_val >> rhs_value; break;
                            // `>>>=` arithmetic right shift: int64_t `>>` is
                            // already sign-preserving (compound_assignments k/l).
                            case vpiArithRShiftOp: rhs_value = current_val >> rhs_value; break;
                            case vpiBitAndOp: rhs_value = current_val & rhs_value; break;
                            case vpiBitOrOp: rhs_value = current_val | rhs_value; break;
                            case vpiBitXorOp: rhs_value = current_val ^ rhs_value; break;
                            default:
                                log_warning("Unsupported compound assignment op %d\n", op_type);
                                break;
                        }
                    } else if (!is_array) {
                        // For simple assignment, resolve bare name to gen-scope if needed
                        if (variables.find(lhs_name) == variables.end()) {
                            std::string gen_scope = get_current_gen_scope();
                            if (!gen_scope.empty()) {
                                std::string hier = gen_scope + "." + lhs_name;
                                if (variables.find(hier) != variables.end()) {
                                    lhs_name = hier;
                                }
                            }
                        }
                    }

                    // Write the value
                    if (is_array && (array_index < 0 || array_index > (1LL << 24))) {
                        // A negative element index (an unhandled $urandom_range
                        // evaluates to -1) wrote BEFORE the vector -- the
                        // (size_t) cast made it look in range -- and corrupted
                        // the heap (ivtest br_gh661a, `free(): invalid
                        // pointer`).  An out-of-range write is ignored (LRM
                        // 7.4.6).  A huge index would resize the vector to
                        // gigabytes, so it is skipped the same way.
                        if (mode_debug)
                            uhdm_trace("        Skip out-of-range write %s[%lld]\n",
                                lhs_name.c_str(), (long long)array_index);
                    } else if (is_array) {
                        if (arrays[lhs_name].size() <= (size_t)array_index) {
                            arrays[lhs_name].resize(array_index + 1, 0);
                        }
                        arrays[lhs_name][array_index] = rhs_value;
                        interp_written_elems_[lhs_name].insert(array_index);
                        if (mode_debug) {
                            uhdm_trace("        Assign: %s[%lld] = %lld\n",
                                lhs_name.c_str(), (long long)array_index, (long long)rhs_value);
                        }
                    } else {
                        variables[lhs_name] = rhs_value;
                        if (mode_debug) {
                            uhdm_trace("        Assign: %s = %lld\n", lhs_name.c_str(), (long long)rhs_value);
                        }
                    }
                }
            }
            break;
        }
        
        case uhdmbegin: {
            const begin* begin_block = any_cast<const begin*>(stmt);
            // Save and initialize block-local variables for proper scoping
            std::map<std::string, std::pair<bool, int64_t>> saved_vars;
            if (begin_block->Variables()) {
                for (auto var : *begin_block->Variables()) {
                    std::string name = std::string(var->VpiName());
                    if (variables.count(name))
                        saved_vars[name] = {true, variables[name]};
                    else
                        saved_vars[name] = {false, 0};
                    // The declaration's initializer (`variable n : natural :=
                    // 3;`, `int k = 5;`), evaluated in declaration order so a
                    // later one can read an earlier one.  It was dropped, so
                    // every block-local started at 0.
                    variables[name] = var->Expr()
                        ? evaluate_expression(var->Expr(), variables, arrays) : 0;
                }
            }
            if (begin_block->Stmts()) {
                for (auto sub_stmt : *begin_block->Stmts()) {
                    interpret_statement(sub_stmt, variables, arrays, break_flag, continue_flag);
                    if (break_flag || continue_flag) break;
                }
            }
            // Restore scoping
            for (auto& [name, saved] : saved_vars) {
                if (saved.first)
                    variables[name] = saved.second;
                else
                    variables.erase(name);
            }
            break;
        }
        
        case uhdmnamed_begin: {
            const named_begin* named_block = any_cast<const named_begin*>(stmt);
            std::string block_name = std::string(named_block->VpiName());
            // Save and initialize block-local variables for proper scoping
            std::map<std::string, std::pair<bool, int64_t>> saved_vars;
            // Create module-level wires for each block-local variable using
            // the hierarchical name `\<block>.<var>` so a later
            // `out = blk.x` (vpiHierPath) can resolve to it and the
            // post-interpreter init-action emission can find a real wire to
            // drive.  Without this, `\blk.x` doesn't exist and the value
            // `x = 1` set inside the block is dropped on block exit
            // (yosys/tests/simple/matching_end_labels.sv).
            if (named_block->Variables()) {
                for (auto var : *named_block->Variables()) {
                    std::string name = std::string(var->VpiName());
                    if (variables.count(name))
                        saved_vars[name] = {true, variables[name]};
                    else
                        saved_vars[name] = {false, 0};
                    // The declaration's initializer (`variable n : natural :=
                    // 3;`, `int k = 5;`), evaluated in declaration order so a
                    // later one can read an earlier one.  It was dropped, so
                    // every block-local started at 0.
                    variables[name] = var->Expr()
                        ? evaluate_expression(var->Expr(), variables, arrays) : 0;
                    if (!block_name.empty()) {
                        std::string hier_name = block_name + "." + name;
                        if (!module->wire(RTLIL::escape_id(hier_name))) {
                            int w = get_width(var, current_instance);
                            if (w <= 0) w = 1;
                            module->addWire(RTLIL::escape_id(hier_name), w);
                        }
                    }
                }
            }
            if (named_block->Stmts()) {
                for (auto sub_stmt : *named_block->Stmts()) {
                    interpret_statement(sub_stmt, variables, arrays, break_flag, continue_flag);
                    if (break_flag || continue_flag) break;
                }
            }
            // Record the final block-local value under the hierarchical
            // name BEFORE restoring scoping, so subsequent `blk.x` reads
            // resolve via the `variables[block.x]` entry and the wire
            // gets a driver in import_initial_interpreted.  Mask the
            // value to the variable's declared width so a write like
            // `x = 2` to `reg x` (1 bit) stores 0, not 2.
            if (!block_name.empty() && named_block->Variables()) {
                for (auto var : *named_block->Variables()) {
                    std::string name = std::string(var->VpiName());
                    if (variables.count(name)) {
                        int w = get_width(var, current_instance);
                        int64_t v = variables[name];
                        if (w > 0 && w < 64) {
                            int64_t mask = (1LL << w) - 1;
                            v &= mask;
                        }
                        variables[block_name + "." + name] = v;
                    }
                }
            }
            // Restore scoping
            for (auto& [name, saved] : saved_vars) {
                if (saved.first)
                    variables[name] = saved.second;
                else
                    variables.erase(name);
            }
            break;
        }
        
        case uhdmif_stmt: {
            const if_stmt* if_s = any_cast<const if_stmt*>(stmt);
            if (if_s->VpiCondition()) {
                int64_t cond_value = evaluate_expression(if_s->VpiCondition(), variables, arrays);
                if (cond_value != 0) {
                    if (if_s->VpiStmt()) {
                        interpret_statement(if_s->VpiStmt(), variables, arrays, break_flag, continue_flag);
                    }
                }
            }
            break;
        }
        
        case uhdmif_else: {
            const if_else* if_else_s = any_cast<const if_else*>(stmt);
            if (if_else_s->VpiCondition()) {
                int64_t cond_value = evaluate_expression(if_else_s->VpiCondition(), variables, arrays);
                if (cond_value != 0) {
                    if (if_else_s->VpiStmt()) {
                        interpret_statement(if_else_s->VpiStmt(), variables, arrays, break_flag, continue_flag);
                    }
                } else {
                    if (if_else_s->VpiElseStmt()) {
                        interpret_statement(if_else_s->VpiElseStmt(), variables, arrays, break_flag, continue_flag);
                    }
                }
            }
            break;
        }
        
        case uhdmfor_stmt: {
            const for_stmt* for_s = any_cast<const for_stmt*>(stmt);

            // Detect for-loop variable declarations (integer_var in ForInitStmt LHS)
            // These shadow outer variables and must be removed after the loop
            std::vector<std::string> loop_var_names;
            auto detect_loop_vars = [&](const any* init) {
                if (init && init->UhdmType() == uhdmassignment) {
                    const assignment* a = any_cast<const assignment*>(init);
                    if (a->Lhs() && is_integer_var_type(a->Lhs()->UhdmType())) {
                        loop_var_names.push_back(
                            std::string(any_cast<const UHDM::variables*>(a->Lhs())->VpiName()));
                    }
                }
            };
            if (for_s->VpiForInitStmt()) {
                detect_loop_vars(for_s->VpiForInitStmt());
            }
            if (for_s->VpiForInitStmts()) {
                for (auto init_stmt : *for_s->VpiForInitStmts()) {
                    detect_loop_vars(init_stmt);
                }
            }

            // Save any existing values that will be shadowed
            std::map<std::string, std::pair<bool, int64_t>> saved_loop_vars;
            for (auto& vname : loop_var_names) {
                auto it = variables.find(vname);
                if (it != variables.end())
                    saved_loop_vars[vname] = {true, it->second};
                else
                    saved_loop_vars[vname] = {false, 0};
            }

            // Execute init statement(s)
            if (for_s->VpiForInitStmt()) {
                interpret_statement(for_s->VpiForInitStmt(), variables, arrays, break_flag, continue_flag);
            }
            if (for_s->VpiForInitStmts()) {
                for (auto init_stmt : *for_s->VpiForInitStmts()) {
                    interpret_statement(init_stmt, variables, arrays, break_flag, continue_flag);
                }
            }

            // A VHDL for loop's range is evaluated ONCE, on entry (LRM
            // 10.10): `for i in 1 to n loop n := 3; ...` still runs n's
            // entry value times.  Surelog lowers it to `for (i = 1; i <= n;
            // i++)`, whose condition SystemVerilog re-reads every iteration,
            // so for a VHDL loop every variable the condition reads, except
            // the loop variable the increment steps, is read at its entry
            // value.
            std::map<std::string, int64_t> range_snapshot;
            if (for_s->VpiCondition() && is_vhdl_source(for_s)) {
                std::set<std::string> stepped;
                auto note_stepped = [&](const any* inc) {
                    if (auto a = any_cast<const assignment*>(inc))
                        if (a->Lhs()) stepped.insert(std::string(a->Lhs()->VpiName()));
                };
                if (for_s->VpiForIncStmt()) note_stepped(for_s->VpiForIncStmt());
                if (for_s->VpiForIncStmts())
                    for (auto inc : *for_s->VpiForIncStmts()) note_stepped(inc);
                std::function<void(const any*)> walk = [&](const any* e) {
                    if (!e) return;
                    if (auto r = any_cast<const ref_obj*>(e)) {
                        std::string n(r->VpiName());
                        if (!stepped.count(n) && variables.count(n))
                            range_snapshot[n] = variables[n];
                    } else if (auto o = any_cast<const operation*>(e)) {
                        if (o->Operands())
                            for (auto x : *o->Operands()) walk(x);
                    }
                };
                if (!stepped.empty()) walk(for_s->VpiCondition());
            }
            auto loop_condition = [&]() -> int64_t {
                std::map<std::string, int64_t> current;
                for (auto& [n, v] : range_snapshot) {
                    current[n] = variables[n];
                    variables[n] = v;
                }
                int64_t c = evaluate_expression(for_s->VpiCondition(), variables, arrays);
                for (auto& [n, v] : current) variables[n] = v;
                return c;
            };

            // Execute loop
            int iteration_count = 0;
            const int MAX_ITERATIONS = 100000; // Safety limit

            while (iteration_count < MAX_ITERATIONS) {
                // Check condition
                if (for_s->VpiCondition()) {
                    int64_t cond_value = loop_condition();
                    if (cond_value == 0) {
                        break;
                    }
                }

                // Execute body
                if (for_s->VpiStmt()) {
                    interpret_statement(for_s->VpiStmt(), variables, arrays, break_flag, continue_flag);
                }

                if (break_flag) {
                    break_flag = false;
                    break;
                }

                if (continue_flag) {
                    continue_flag = false;
                }

                // Execute increment statement(s)
                if (for_s->VpiForIncStmt()) {
                    interpret_statement(for_s->VpiForIncStmt(), variables, arrays, break_flag, continue_flag);
                }
                if (for_s->VpiForIncStmts()) {
                    for (auto inc_stmt : *for_s->VpiForIncStmts()) {
                        interpret_statement(inc_stmt, variables, arrays, break_flag, continue_flag);
                    }
                }

                iteration_count++;
            }

            // A loop stopped by the cap has NOT finished: its variables hold
            // a partial result (a 9M-iteration `acc = acc + 1` read 100001).
            // Abandon the block rather than emit it (interp_budget_exceeded_).
            if (iteration_count >= MAX_ITERATIONS) {
                log_warning("For loop exceeded maximum iterations (%d)\n", MAX_ITERATIONS);
                interp_budget_exceeded_ = true;
            }

            // Remove for-loop declared variables so bare name reverts to
            // gen-scope hierarchical lookup (variable shadowing ends)
            for (auto& vname : loop_var_names) {
                auto& saved = saved_loop_vars[vname];
                if (saved.first)
                    variables[vname] = saved.second;
                else
                    variables.erase(vname);
            }
            break;
        }
        
        case uhdmoperation: {
            // Handle operations that are statements (like i++)
            evaluate_expression(stmt, variables, arrays);
            break;
        }

        case uhdmbreak_stmt: {
            // `break` — stop the innermost loop.  Enclosing loop/begin handlers
            // check this flag after each statement and clear it.  VHDL's
            // `exit when c` carries its condition on the statement.
            auto bs = any_cast<const UHDM::break_stmt*>(stmt);
            if (!bs->Condition() || evaluate_expression(bs->Condition(), variables, arrays) != 0)
                break_flag = true;
            break;
        }

        case uhdmcontinue_stmt: {
            // `continue` — skip to the next iteration of the innermost loop
            // (VHDL `next when c`: only when c holds).
            auto cs = any_cast<const UHDM::continue_stmt*>(stmt);
            if (!cs->Condition() || evaluate_expression(cs->Condition(), variables, arrays) != 0)
                continue_flag = true;
            break;
        }

        case uhdmrepeat: {
            // `repeat (N) body` — execute body N times (N evaluated once).
            const UHDM::repeat* rep = any_cast<const UHDM::repeat*>(stmt);
            int64_t count = 0;
            if (rep->VpiCondition())
                count = evaluate_expression(rep->VpiCondition(), variables, arrays);
            const int64_t MAX_ITERATIONS = 100000;
            if (count > MAX_ITERATIONS) interp_budget_exceeded_ = true;
            for (int64_t i = 0; i < count && i < MAX_ITERATIONS; i++) {
                if (rep->VpiStmt())
                    interpret_statement(rep->VpiStmt(), variables, arrays, break_flag, continue_flag);
                if (break_flag) { break_flag = false; break; }
                if (continue_flag) continue_flag = false;
            }
            break;
        }

        case uhdmwhile_stmt: {
            // `while (cond) body`
            const while_stmt* ws = any_cast<const while_stmt*>(stmt);
            int iter = 0;
            const int MAX_ITERATIONS = 100000;
            while (true) {
                if (iter++ >= MAX_ITERATIONS) { interp_budget_exceeded_ = true; break; }
                if (!ws->VpiCondition()) break;
                if (evaluate_expression(ws->VpiCondition(), variables, arrays) == 0) break;
                if (ws->VpiStmt())
                    interpret_statement(ws->VpiStmt(), variables, arrays, break_flag, continue_flag);
                if (break_flag) { break_flag = false; break; }
                if (continue_flag) continue_flag = false;
            }
            break;
        }

        case uhdmforever_stmt: {
            // `forever body` in an initial block: it terminates only through a
            // `break` (sv-elab regress.sv r34, `if (i == 4) break; q[i] = 1;
            // i = i + 1;`).  It was not interpreted at all, so the block
            // produced no init and `q` stayed undriven.  Bounded like
            // `while`: a loop that never breaks stops at MAX_ITERATIONS.
            const UHDM::forever_stmt* fs = any_cast<const UHDM::forever_stmt*>(stmt);
            int iter = 0;
            const int MAX_ITERATIONS = 100000;
            while (fs->VpiStmt()) {
                if (iter++ >= MAX_ITERATIONS) { interp_budget_exceeded_ = true; break; }
                interpret_statement(fs->VpiStmt(), variables, arrays, break_flag, continue_flag);
                if (break_flag) { break_flag = false; break; }
                if (continue_flag) continue_flag = false;
            }
            break;
        }

        case uhdmdo_while: {
            // `do body while (cond)` — body runs at least once.
            const UHDM::do_while* dw = any_cast<const UHDM::do_while*>(stmt);
            int iter = 0;
            const int MAX_ITERATIONS = 100000;
            do {
                if (dw->VpiStmt())
                    interpret_statement(dw->VpiStmt(), variables, arrays, break_flag, continue_flag);
                if (break_flag) { break_flag = false; break; }
                if (continue_flag) continue_flag = false;
                if (!dw->VpiCondition()) break;
                if (evaluate_expression(dw->VpiCondition(), variables, arrays) == 0) break;
                if (iter++ >= MAX_ITERATIONS) { interp_budget_exceeded_ = true; break; }
            } while (true);
            break;
        }

        default:
            if (mode_debug) {
                uhdm_trace("        Unsupported statement type %d\n", stmt_type);
            }
            break;
    }
}

YOSYS_NAMESPACE_END