/*
 * UHDM to RTLIL Translation Frontend for Yosys
 * 
 * This header defines the main structures and classes for translating
 * UHDM (Universal Hardware Data Model) to Yosys RTLIL format.
 * 
 * Architecture inspired by Yosys Verific frontend.
 */

#ifndef UHDM2RTLIL_H
#define UHDM2RTLIL_H

#include <functional>
#include <uhdm/uhdm.h>
#include <uhdm/Serializer.h>
#include <uhdm/ElaboratorListener.h>
#include <uhdm/vpi_user.h>
#include <uhdm/sv_vpi_user.h>
#include <uhdm/uhdm_types.h>
#include <uhdm/stmt.h>
#include <uhdm/expr.h>
#include <uhdm/constant.h>
#include <uhdm/operation.h>
#include <uhdm/ref_obj.h>
#include <uhdm/hier_path.h>
#include <uhdm/interface_inst.h>
#include <uhdm/interface_typespec.h>
#include <uhdm/ref_typespec.h>
#include <uhdm/struct_typespec.h>
#include <uhdm/package.h>
#include <uhdm/ExprEval.h>
#include <uhdm/task_call.h>
#include <uhdm/task.h>
#include <uhdm/assert_stmt.h>
#include <uhdm/property_spec.h>

#include "kernel/yosys.h"
#include "kernel/sigtools.h"
#include "kernel/celltypes.h"
#include "kernel/consteval.h"
#include "kernel/log.h"

namespace UHDM { class UhdmListener; }

YOSYS_NAMESPACE_BEGIN

using namespace UHDM;

// Yosys 0.71 interns IdStrings per Design (kernel/twine.h): an IdString is an
// index into ONE design's TwinePool, so string <-> IdString conversion needs
// that pool, and IdString lost str()/c_str() and its std::string constructor.
// read_uhdm imports into exactly one design, and UhdmImporter's constructor
// points uhdm_id_design at it, so these helpers -- usable from the file-scope
// static helpers too -- always intern into the design being imported.
extern RTLIL::Design *uhdm_id_design;
inline RTLIL::IdString uid(std::string_view s) { return uhdm_id_design->twines().add(s); }
inline std::string ustr(RTLIL::IdString id) { return uhdm_id_design->twines().str(id); }
template<typename D> inline std::string ustr(const RTLIL::WrappedIdBase<D> &n) { return n.str(); }
inline const std::string &ustr(const std::string &s) { return s; }
template<typename T> requires requires(const T *o) { o->name.str(); }
inline std::string ustr(const T *obj) { return obj->name.str(); }
// 0.71 removed log_id(); keep its meaning (the unescaped name, valid for the
// full expression -- every call site passes it straight to a log/printf).
#define log_id(x) (RTLIL::unescape_id(ustr(x)).c_str())

// read_uhdm's debug TRACE, printed only under `read_uhdm -debug`.
//
// The frontend carries ~1300 of these.  They used to call `log()` directly,
// with no `mode_debug` guard -- against this project's own rule ("Check
// `mode_debug` before logging") -- so EVERY read printed them: 99 lines on
// `test/simple_counter`, the smallest test in the suite, and 292 MB in the
// first 7 minutes of BlackParrot's bp_unicore (~640 KB/s), which alone makes a
// 125-row sweep unusable in CI.
//
// This is a MACRO, not a member function, for two reasons: ~40 of the call
// sites are in file-scope `static` helpers that have no `this` to reach
// `mode_debug` through, and Yosys 0.70's `log()` is a variadic TEMPLATE over
// `FmtString` (compile-time format checking) rather than a C varargs function,
// so a va_list forwarder is not available.  The macro keeps the format
// checking and costs nothing when tracing is off.
extern bool uhdm_trace_enabled;
#define uhdm_trace(...) \
    do { if (YOSYS_NAMESPACE_PREFIX uhdm_trace_enabled) log(__VA_ARGS__); } while (0)

// Cast a statement that a case-label assumes is a `vpiAssignment` to `assignment*`.
//
// IMPORTANT: `vpiAssignment` (UHDM class `assignment`) and `vpiAssignStmt` (UHDM
// class `assign_stmt`) are DISTINCT, `final` UHDM classes with DIFFERENT member
// layouts — `assignment` additionally carries `vpiOpType_`/`vpiBlocking_`/delay/
// event members, so `Lhs()`/`Rhs()` sit at different offsets, and `assign_stmt`
// has NO `VpiBlocking()`/`VpiOpType()` at all.  `UHDM::any_cast` is RTTI-checked,
// so `any_cast<const assignment*>(assign_stmt)` returns `nullptr`; any code that
// shares a single `case vpiAssignment: case vpiAssignStmt:` and then dereferences
// the `assignment*` will CRASH (or silently drop the statement) on an
// `assign_stmt`.  Such sites must be given proper per-type handling (see the
// correct pattern at process.cpp:7740 / process_helper.cpp:406, which dispatch to
// `assign_stmt` explicitly).  Until a given site is converted, route its cast
// through this helper so we FAIL LOUDLY with an actionable message instead of
// crashing or corrupting memory.
static inline const UHDM::assignment* require_assignment(const UHDM::any* s,
                                                         const char* ctx) {
    if (auto a = any_cast<const UHDM::assignment*>(s)) return a;
    log_error("UHDM: %s: statement is a %s, not a vpiAssignment(assignment). This "
              "code path shares one case for vpiAssignment/vpiAssignStmt but only "
              "handles `assignment`; `assign_stmt` is a different UHDM class (no "
              "VpiBlocking/VpiOpType, different layout) and needs its own handling. "
              "Please add per-type handling here.\n",
              ctx, s ? UHDM::UhdmName(s->UhdmType()).c_str() : "<null>");
    return nullptr;  // unreachable: log_error() aborts
}

// A subprogram of the IEEE VHDL library (`ieee@numeric_std.resize`,
// `ieee@std_logic_1164.rising_edge`).  Surelog restores those packages from
// its precompiled cache and BINDS calls to their real bodies, which the reader
// does not inline (their std_ulogic lookup tables, attributes and unconstrained
// locals); the calls it understands are recognised by name instead, exactly as
// when they were unbound.
static inline bool is_ieee_subprogram(const UHDM::any* tf) {
    if (!tf) return false;
    std::string_view full;
    if (auto f = dynamic_cast<const UHDM::task_func*>(tf)) full = f->VpiFullName();
    return full.substr(0, 5) == "ieee@";
}

// A TEXTIO procedure of the std / ieee libraries (`write (l, v)`,
// `writeline (output, l)`, `hread`, ...): line and file I/O, which has no
// hardware meaning.  Surelog binds these calls to their library bodies (since
// its overload rebinding), and inlining std_logic_1164's `write` read its
// mvl9_to_char table ("Could not find wire 'mvl9_to_char'", 106 sweep
// cases).  Skipped like any other simulation-only statement.  A user
// procedure of the same name keeps its body.
static inline bool is_vhdl_textio_subprogram(const UHDM::any* tf) {
    auto f = dynamic_cast<const UHDM::task_func*>(tf);
    if (!f) return false;
    std::string_view full = f->VpiFullName();
    if (full.substr(0, 4) != "std@" && full.substr(0, 5) != "ieee@") return false;
    static const char* const names[] = {"read", "write", "readline", "writeline", "hread", "hwrite",
                                        "oread", "owrite", "bread", "bwrite", "sread", "swrite",
                                        "justify", "flush", "deallocate", "file_open", "file_close", "tee"};
    std::string_view nm = f->VpiName();
    for (auto n : names)
        if (nm == n) return true;
    return false;
}

// A VHDL string or bit-string literal used as a vector (`"010"`, `x"F0"`):
// a constant whose source text is quoted.  It has no type of its own and
// takes the one its context expects; a SystemVerilog literal (`3'b010`) never
// is quoted, and an SV string literal is a vpiStringConst.
// An object read from a VHDL source file (.vhd / .vhdl).
// functions.cpp: the VHDL process variables a subprogram body assigns, and
// those assigned by the functions an expression calls.
void vhdl_outer_vars_written(const UHDM::any* body, std::set<std::string>& out);
void vhdl_calls_outer_vars_written(const UHDM::any* e, std::set<std::string>& out);
const UHDM::class_defn* vhdl_protected_class_of(const UHDM::any* v);
bool vhdl_protected_method_object(const UHDM::method_func_call* mc, std::string& obj);
// process.cpp: drop every earlier write of `target` from cr's switches (later wins).
void remove_target_from_switches(YOSYS_NAMESPACE_PREFIX RTLIL::CaseRule* cr, const YOSYS_NAMESPACE_PREFIX RTLIL::SigSpec& target);
static inline bool is_vhdl_source(const UHDM::any* o) {
    if (!o) return false;
    std::string_view f = o->VpiFile();
    auto ends = [&](std::string_view x) { return f.size() >= x.size() && f.substr(f.size() - x.size()) == x; };
    return ends(".vhd") || ends(".vhdl") || ends(".VHD") || ends(".VHDL");
}

static inline bool is_vhdl_string_literal(const UHDM::any* e) {
    auto c = dynamic_cast<const UHDM::constant*>(e);
    if (!c || c->VpiConstType() == vpiStringConst) return false;
    std::string_view d = c->VpiDecompile();
    size_t q = d.find('"');
    if (q == std::string_view::npos || d.size() < q + 2 || d.back() != '"') return false;
    for (size_t i = 0; i < q; i++)
        if (!isalpha((unsigned char)d[i])) return false;
    return true;
}

// Parse VpiValue format strings ("HEX:BB", "BIN:1010", "UINT:42", etc.) to integer
static inline int parse_vpi_value_to_int(const std::string& vpi_value) {
    size_t colon_pos = vpi_value.find(':');
    if (colon_pos == std::string::npos)
        return std::stoi(vpi_value);

    std::string type_part = vpi_value.substr(0, colon_pos);
    std::string value_part = vpi_value.substr(colon_pos + 1);

    // This helper returns an `int`, so only the low bits matter; guard against
    // wide constants (e.g. a 160-bit `logic [159:0]` value) whose string would
    // overflow std::stoul/stoi by keeping only the low-order digits.
    try {
        if (type_part == "HEX") {
            if (value_part.size() > 8) value_part = value_part.substr(value_part.size() - 8);
            return (int)std::stoul(value_part, nullptr, 16);
        } else if (type_part == "BIN") {
            if (value_part.size() > 32) value_part = value_part.substr(value_part.size() - 32);
            return (int)std::stoul(value_part, nullptr, 2);
        } else { // UINT, INT, DEC
            return (int)std::stoll(value_part);
        }
    } catch (const std::exception&) {
        return 0;
    }
}

// The 64-bit twin, for a value that is to be REBUILT at its declared width
// rather than used as an index or a count.  A struct-parameter field is
// resolved to a decimal string by eval_param_struct_field and rebuilt with
// `RTLIL::Const(value, field_width)`: through the 32-bit parser a 36-bit
// field holding 36'h0A0000000 (VeeR EH2's DATA_ACCESS_ADDR2) came back as
// -1610612736 and was sign-extended to 36'hFA0000000, so every
// `(addr | MASK) == (ADDR | MASK)` window test with bit 31 set in ADDR failed
// and eh2_lsu_addrcheck flagged an access fault on every non-DCCM access
// (116 diverging co-simulated cycles; 8 EH2 rows share the parameter).
static inline long long parse_vpi_value_to_int64(const std::string& vpi_value) {
    size_t colon_pos = vpi_value.find(':');
    if (colon_pos == std::string::npos)
        return std::stoll(vpi_value);
    std::string type_part = vpi_value.substr(0, colon_pos);
    std::string value_part = vpi_value.substr(colon_pos + 1);
    try {
        if (type_part == "HEX") {
            if (value_part.size() > 16) value_part = value_part.substr(value_part.size() - 16);
            return (long long)std::stoull(value_part, nullptr, 16);
        } else if (type_part == "BIN") {
            if (value_part.size() > 64) value_part = value_part.substr(value_part.size() - 64);
            return (long long)std::stoull(value_part, nullptr, 2);
        } else { // UINT, INT, DEC
            return std::stoll(value_part);
        }
    } catch (const std::exception&) {
        return 0;
    }
}

// Forward declarations
struct UhdmImporter;

// What a bare `generate ... endgenerate` region holds that Surelog did NOT lift
// into the module's own Process() / Cont_assigns(): an always block or a
// continuous assign written directly in the region NEXT TO a genvar loop stays
// only under Gen_stmts() -> gen_region -> begin (cv32e40p_register_file_ff's
// "R0 is nil" always_ff, so `mem[0]` had no driver).  A region without a
// loop is lifted, so entries are deduplicated by source location against the
// lifted lists.  gen_for / gen_if / gen_case inside the region are already
// materialised as gen_scope_arrays and are skipped.
void gen_region_extras(const UHDM::module_inst* m,
                       UHDM::VectorOfprocess_stmt* procs,
                       UHDM::VectorOfcont_assign* cas);

// Clock and reset information for sequential logic
struct UhdmClocking {
    RTLIL::Module *module = nullptr;
    RTLIL::SigBit clock_sig = State::Sx;
    RTLIL::SigBit reset_sig = State::Sx;
    bool posedge_clk = true;
    bool negedge_reset = true;
    bool has_reset = false;
    
    UhdmClocking() {}
    UhdmClocking(UhdmImporter *importer, const UHDM::any* sens_list);
    
    // Helper methods for analyzing sensitivity lists
    void analyze_sensitivity_list(UhdmImporter *importer, const UHDM::VectorOfany* sensitivity);
    void analyze_statement_for_clocking(UhdmImporter *importer, const UHDM::any* stmt);
    
    // Helper methods for creating flip-flops with proper clocking
    RTLIL::Cell *addDff(IdString name, SigSpec sig_d, SigSpec sig_q, Const init_value = Const());
    RTLIL::Cell *addAdff(IdString name, SigSpec sig_d, SigSpec sig_q, Const arst_value);
};

// Function call context for tracking individual function invocations
struct FunctionCallContext {
    // Identification
    std::string function_name;
    std::string instance_id;  // Unique ID like func$file:line$idx
    
    // Variable tracking
    std::map<std::string, RTLIL::SigSpec> wire_mappings;    // Variable -> Wire
    std::map<std::string, RTLIL::Const> const_values;       // Variable -> Const value
    std::map<std::string, RTLIL::Const> const_wire_values; // Track constant values of wires
    std::vector<RTLIL::SigSpec> arguments;
    
    // Metadata
    int call_depth;
    int source_line;
    std::string source_file;
    const UHDM::func_call* call_site;
    const UHDM::function* func_def;
    
    // For connecting instances
    RTLIL::Wire* result_wire;
    std::vector<RTLIL::Wire*> output_wires;
};

// Call stack manager for recursive function handling
class FunctionCallStack {
private:
    std::vector<FunctionCallContext> stack;
    std::map<std::string, RTLIL::Process*> generated_processes;
    std::map<std::string, RTLIL::SigSpec> memoized_results;
    static constexpr int MAX_DEPTH = 100;
    
public:
    // Stack operations
    bool push(FunctionCallContext ctx) {
        if (stack.size() >= MAX_DEPTH) {
            return false;
        }
        stack.push_back(std::move(ctx));
        return true;
    }
    
    void pop() {
        if (!stack.empty()) {
            stack.pop_back();
        }
    }
    
    // Return pointer to current context (top of stack), nullptr if empty
    FunctionCallContext* current() {
        if (!stack.empty()) {
            return &stack.back();
        }
        return nullptr;
    }
    
    const FunctionCallContext* parent() const {
        if (stack.size() < 2) {
            return nullptr;
        }
        return &stack[stack.size() - 2];
    }
    
    // Query operations
    bool isRecursive(const std::string& func_name) const {
        for (const auto& ctx : stack) {
            if (ctx.function_name == func_name) {
                return true;
            }
        }
        return false;
    }
    
    int getCallDepth(const std::string& func_name) const {
        int depth = 0;
        for (const auto& ctx : stack) {
            if (ctx.function_name == func_name) {
                depth++;
            }
        }
        return depth;
    }
    
    std::string generateInstanceId(const std::string& func_name, const std::string& filename, int line, int idx) {
        return stringf("%s$func$%s:%d$%d", func_name.c_str(), filename.c_str(), line, idx);
    }
    
    // Memoization
    bool hasCachedResult(const std::string& key) const {
        return memoized_results.count(key) > 0;
    }
    
    RTLIL::SigSpec getCachedResult(const std::string& key) const {
        auto it = memoized_results.find(key);
        return it != memoized_results.end() ? it->second : RTLIL::SigSpec();
    }
    
    void cacheResult(const std::string& key, RTLIL::SigSpec result) {
        memoized_results[key] = result;
    }
    
    // Check if empty
    bool empty() const { return stack.empty(); }
    
    // Get stack size
    size_t size() const { return stack.size(); }
};

// Main importer class for UHDM to RTLIL conversion
struct UhdmImporter {
    RTLIL::Design *design;
    RTLIL::Module *module;
    
    // Maps for tracking UHDM objects to RTLIL equivalents
    std::map<const any*, RTLIL::SigBit> net_map;
    std::map<const any*, RTLIL::Wire*> wire_map;
    std::map<std::string, RTLIL::Wire*> name_map;
    // Per interface-instance name (incl. array index, e.g. "arr[0]") -> the
    // ordered list of its signal names ("vld","dat",...).  Populated when
    // interface instances are imported; used to expand an interface-array
    // element connection (`.b(arr[0])`) into individual signal connections.
    std::map<std::string, std::vector<std::string>> iface_inst_vars_;
    // Cross-module reference (XMR) reads `u_processor.internal_ready` recorded
    // during cont_assign import (when the child cell doesn't exist yet) as
    // (parent module, instance name, signal name); resolved at the end of
    // import_design once every cell exists (github #450).
    std::vector<std::tuple<RTLIL::Module*, std::string, std::string>> pending_xmr_reads_;
    // ABSOLUTE upward references `top.mode` read from below the root (#2060):
    // (module, port name, root module name, path below the root).  The
    // module gets an input port; resolve_upward_refs() threads it up through
    // every instantiating module to the root's own signal.
    std::vector<std::tuple<RTLIL::Module*, std::string, std::string, std::string>> pending_upward_refs_;
    // Deferred cross-module WRITES: (module, child instance, signal, value).
    std::vector<std::tuple<RTLIL::Module*, std::string, std::string, RTLIL::SigSpec>>
        pending_xmr_writes_;
    // Interface signal wire name ("s.req") -> its packed struct/union typespec,
    // recorded when the interface port's field wires are created so a struct
    // field access (`s.req.adr`) in import_hier_path can slice the member.
    std::map<std::string, const UHDM::typespec*> iface_signal_struct_ts_;
    // Per-dimension (low, size) of a MULTI-DIM unpacked interface array member
    // (`DCacheTagPath tagArrayDataOut[WAYS][PORTS]`), row-major, element 0 at
    // the LSBs of the flat wire -- so `p.m[i][j]` can select its element.
    std::map<std::string, std::vector<std::pair<int,int>>> iface_array_dims_;
    // Every interface signal wire's own typespec (`\<port>.<sig>` -> typespec),
    // recorded when the wire is created, so an element/part select on a PACKED
    // multi-dimensional or non-zero-LSB interface member (`iccm_mem_export.
    // iccm_addr_bank[i]` on `logic [N-1:0][17:4]`, VeeR el2_ifu_iccm_mem) can
    // be mapped to the element slice instead of a raw bit.
    std::map<std::string, const UHDM::typespec*> iface_signal_ts_;
    bool iface_signal_packed_geometry(const std::string& full, int wire_width,
                                      int& n_outer, int& o_left, int& o_right, int& elem_w);
    // Flattened interface unpacked-ARRAY signal wire name ("intf.req_dly") ->
    // per-element width, recorded when the array wire is materialized so an
    // element bit-select `req_dly[i]` extracts elem_w bits (not 1).
    std::map<std::string, int> iface_array_elem_width_;

    // Per-field modport direction for a modport port, keyed
    // "module:port:field" -> VpiDirection (1=in,2=out,3=inout).  Recorded by
    // import_port's modport field loop; read by expand_interfaces so the ARRAY
    // elements `port[i].field` (created by the interface-instance import without a
    // modport direction, and expanded in a different iteration) inherit the right
    // per-signal direction.
    std::map<std::string, int> modport_field_dir_;
    // A modport port that RENAMES an interface member -- `modport M(output
    // .Dout(dinit))` (LRM 25.5.4) -- is declared on the module as `<port>.Dout`
    // but connects to the instance's `<inst>.dinit`.  Keyed like
    // modport_field_dir_ ("<module>:<port>:<field>"), value = the member the
    // modport expression names.  Absent for a plain `output dinit`.
    std::map<std::string, std::string> modport_field_src_;

    // Track module instances to avoid duplicates
    // Key: module_name + parameter signature
    std::set<std::string> imported_module_signatures;
    // True while a `$bits(<typedef>)` is measured in the DECLARING instance
    // (current_instance temporarily moved there): only then may a parameter
    // reference take that instance's Param_assigns override over the RTLIL
    // module's own parameter table.
    bool measuring_in_declaring_scope_ = false;
    // Maps each imported instance (module_inst) to the RTLIL module name it was
    // imported as — including the `$paramod\...` specialization.  Used when
    // creating a child cell so it lands in the PARENT's specialized module, not
    // the base (EnumParameterInNestedModules: a nested parameterized instance).
    std::map<const UHDM::module_inst*, std::string> inst_to_modname_;
    // Definitions with at least one instance that overrides no parameter.
    std::set<std::string> defs_default_instantiated;
    bool string_default_never_elaborated(const UHDM::module_inst* module_def, const std::string& name);
    // Authoritative RTLIL module name per dedup signature: the typaram widths
    // probed at signature time are approximate, so a dedup HIT cannot
    // reconstruct the registered `$paramod…$typaram_…` name — read it from
    // the name recorded when the signature was first imported.
    std::map<std::string, std::string> signature_to_modname_;

    // Track nets driven by module instance output ports
    // These should not have the \reg attribute even if declared as reg
    std::set<std::string> instance_output_driven_nets;

    // Track top-level modules (those with vpiTop:1 property)
    std::set<std::string> top_level_modules;
    // True while importing a definition from AllModules, where parameters sit
    // at their DEFAULTS.  Diagnostics that depend on a resolved parameter
    // binding (an unresolved struct-member read on a `parameter type T = logic`
    // port) are meaningless in that pass and must not reach the warning stream.
    bool in_allmodules_pass_ = false;

    // Track modules reachable from any top via Modules() — i.e. modules whose
    // ref_module child cells will be created by import_module_hierarchy().
    // For modules NOT in this set (e.g. orphan modules with no top), import_module()
    // must materialise their Ref_modules() entries itself.
    std::set<std::string> hierarchy_reachable_modules;
    
    // Track interface instance parameters (interface_name -> param_name -> value)
    std::map<std::string, std::map<std::string, int>> interface_parameters;
    
    // Track package definitions and their contents
    // Key: package_name, Value: package object
    std::map<std::string, const UHDM::package*> package_map;
    
    // Track package typespecs for type resolution
    // Key: fully qualified name (package::type), Value: typespec
    std::map<std::string, const UHDM::typespec*> package_typespec_map;
    
    // Track package parameters
    // Key: fully qualified name (package::param), Value: constant value
    std::map<std::string, RTLIL::Const> package_parameter_map;
    // Declared LSB of a package / $unit parameter whose range is not
    // zero-based (`parameter bit [31:6] X`): a select writes bit NUMBERS,
    // which are that much above the constant's own bit 0.
    std::map<std::string, int> package_parameter_lsb;
    // Design-wide enum-constant name -> value, for a bare ref to a gen-scope/
    // local enum constant whose ref_obj has no Actual_group (ibex_multdiv's
    // gen-scope-local `typedef enum {MULL,MULH}` used as `mult_state_d = MULL`).
    // Names that map to conflicting values across the design are ambiguous and
    // left unresolved.  Built lazily on first miss.
    std::map<std::string, RTLIL::Const> enum_const_values_;
    std::set<std::string> enum_const_ambiguous_;
    bool enum_const_map_built_ = false;
    void build_enum_const_map();
    // The subset of the above that comes from a $unit (compilation-unit)
    // typedef, i.e. a name that is visible in EVERY file of the design and so
    // can never legally also be a net.  Surelog resolves such a name only in
    // the file that declared the typedef; elsewhere it fabricates a 1-bit
    // implicit net and binds the reference to it, so the net import has to
    // recognise and drop those.
    std::set<std::string> unit_enum_const_names_;
    // Block-local `localparam`s (declared inside a begin/for body).  Surelog
    // ALSO fabricates a same-named 1-bit implicit net on the module, so the
    // net is dropped and references resolve through this map instead.
    std::map<std::string, RTLIL::Const> block_localparam_values_;
    std::set<std::string> block_localparam_ambiguous_;
    // Which instance the map was built for.  These localparams are PER
    // MODULE, unlike the design-wide enum-constant map -- a single "built"
    // flag made the map stick to whichever module was imported first, so on a
    // multi-module design every later module saw an empty map.
    const UHDM::any* block_localparam_built_for_ = nullptr;
    bool block_localparam_built_valid_ = false;
    void build_block_localparam_map();
    bool is_block_localparam_net(const UHDM::net* n, const std::string& name);
    bool is_unit_enum_const_net(const UHDM::net* n, const std::string& name);
    // $unit (compilation-unit) TYPEDEF names -> their typespec.  Same Surelog
    // behaviour as for a $unit enum constant, one level up: `$bits(T)` on a
    // $unit typedef `T` in a file other than the one that declared it (through
    // BlackParrot's `*_pkt_width` macros, `$bits(bp_cache_data_mem_opcode_e)`)
    // does not resolve, and Surelog fabricates a 1-bit implicit net named `T`
    // on the module (issue #1747).  Built by build_enum_const_map().
    std::map<std::string, const UHDM::typespec*> unit_typedefs_;
    bool is_unit_typedef_name_net(const UHDM::net* n, const std::string& name,
                                  const UHDM::module_inst* mod);
    // Outer (unpacked/packed) element count of a package parameter that is an
    // array/table (e.g. prim_cipher_pkg::PRESENT_SBOX4 `logic [15:0][3:0]` -> 16),
    // so a `pkg::TABLE[idx]` element-select can derive its element width.
    std::map<std::string, int> package_parameter_elem_count;
    
    // Import modes and options
    bool mode_keep_names = false;  // Use uniquify to avoid naming conflicts
    bool mode_debug = true;
    bool mode_formal = false;
    // read_uhdm -allow-undefined-modules: keep an instance of an undefined module
    // as a blackbox cell instead of refusing the read (see the stub resolution
    // in import_design).
    bool allow_undefined_modules = false;
    
    // Counter for unique cell names
    int logic_not_counter = 0;
    
    // Current instance context for hierarchical path resolution
    const UHDM::module_inst* current_instance = nullptr;
    const UHDM::scope* current_scope = nullptr;
    // The interface instance a METHOD-STYLE call (`u_selector.mux(...)`) is
    // being inlined for: its parameters (DATA_TYPE, WIDTH, ENTRIES) win over
    // the caller's and over the interface definition's defaults while set.
    const UHDM::instance* method_call_inst_ = nullptr;
    // The interface whose method is being inlined through a PORT
    // (`packet_if.pack_payload(...)`): its members are mapped to the port's
    // `<port>.<member>` wires, which have no entry in wire_map.
    const UHDM::interface_inst* method_member_iface_ = nullptr;
    // `$bits` calls whose argument is being MEASURED right
    // now.  Surelog substitutes a parameter's whole expression into every use,
    // so the range of a member can contain a query of that same member
    // (`KEEP_WIDTH = ... $bits(m_axis.tkeep) ...`, `axis_if #(.KEEP_W(KEEP_WIDTH))
    // inner`, `logic [KEEP_W-1:0] tkeep`): re-entering the measurement looped
    // until the stack overflowed (issue #1921).
    pool<const UHDM::any*> type_query_active_;

    // Module DEFINITION name (work@ stripped) -> first-seen ELABORATED instance
    // of that def in the TopModules hierarchy.  AllModules defs carry only
    // DECLARATION-DEFAULT parameter values (e.g. CVA6's `CVA6Cfg =
    // cva6_cfg_empty`), so anything that needs a real parameter VALUE while a
    // def is being imported must consult the elaborated instance instead.
    std::map<std::string, const UHDM::module_inst*> elab_inst_by_def;

    // Current generate scope for naming (deprecated - use gen_scope_stack)
    std::string current_gen_scope;
    
    // Generate scope stack for hierarchical lookups
    std::vector<std::string> gen_scope_stack;
    
    // Get the current full generate scope path
    std::string get_current_gen_scope() const {
        if (gen_scope_stack.empty()) {
            return "";
        }
        std::string path;
        for (size_t i = 0; i < gen_scope_stack.size(); i++) {
            if (i > 0) path += ".";
            path += gen_scope_stack[i];
        }
        return path;
    }

    // Context width for expression evaluation (from LHS of continuous assignments)
    // Used to propagate LHS width into arithmetic operations per Verilog semantics
    int expression_context_width = 0;

    // Context TYPESPEC for expression evaluation — the LHS's struct/array
    // typespec, threaded so a struct assignment pattern (`'{a: x, b: y}`) can
    // size each field to its actual (possibly UNEQUAL) member width instead of
    // assuming ctx_width/field_count.  Null when unknown.
    const UHDM::typespec* expression_context_typespec = nullptr;
    // Width of the LEAF element of the packed-array type a nested assignment
    // pattern fills (`unit_type_t [0:4][0:1]` -> the 2-bit enum).  The inner
    // `'{default: V}` of `'{'{default: V}, ...}` sees only its row width, so
    // without this it filled per BIT (Surelog#2100).  0 = unknown.
    int pattern_elem_leaf_w_ = 0;
    int packed_array_leaf_width(const UHDM::typespec* ts, const UHDM::scope* inst);
    // reeval_stamped_param_assign: every param_assign of a definition, indexed
    // by `<scope>.<param>` (last two full-name segments), built once per
    // definition (the collection is a subtree walk).
    std::map<const UHDM::any*, std::unordered_map<std::string, const UHDM::param_assign*>>
        stamped_pa_def_index_;
    // AllModules definitions by VpiDefName (first occurrence), built lazily.
    std::unordered_map<std::string, const UHDM::module_inst*> all_modules_by_defname_;
    // resolve_iface_param: elaborated module instances by definition name
    // (TopModules depth-first order), built once per import.
    std::unordered_map<std::string, std::vector<const UHDM::module_inst*>> elab_insts_by_def_;
    bool elab_insts_by_def_built_ = false;
    // Elaborated instances that DECLARE a typedef, keyed "file:line:name".
    // A typespec cloned through a type parameter can arrive completely
    // detached (no VpiParent at all); its source location is then the only
    // link back to the scope whose parameters give its members a width.
    std::unordered_map<std::string, std::vector<const UHDM::module_inst*>>
        elab_typedef_owners_;
    bool in_typespec_width_retry_ = false;
    // `$0\<key>`, or the first free `$<k>\<key>`.  A register vector written
    // one bit per generate iteration (15,000 always_ff blocks over one `q`,
    // issue #1842) used to probe `$0\q`, `$1\q`, ... from 0 on every block:
    // quadratic.  The hint is only where the probe starts; every name is still
    // checked against the module.
    std::map<std::pair<RTLIL::Module*, std::string>, int> temp_name_hint_;
    std::string fresh_temp_name(const std::string& key);
    // A parameter of an elaborated instance looked up BY NAME: the instance's
    // own Parameters() first (the first same-named entry decides, even when it
    // is not a `parameter`), then the first `parameter` in a depth-first walk
    // of its generate tree.  Indexed once per instance -- the walk was per
    // bit-select, quadratic in the number of generate iterations (#1842).
    struct InstParamIndex {
        std::unordered_map<std::string, const UHDM::parameter*> own;
        std::unordered_map<std::string, const UHDM::parameter*> gen;
    };
    std::unordered_map<const UHDM::module_inst*, InstParamIndex> inst_param_index_;
    const UHDM::parameter* find_instance_param_by_name(const UHDM::module_inst* m,
                                                       const std::string& name);
    // Delete a module that only existed to fold an expression in isolation,
    // dropping every cached pointer to the wires it owned first.
    void discard_eval_module(RTLIL::Module* tmp);
    void build_elab_index();
    // Modules the AllModules (definition) pass created, by RTLIL name.  A
    // `parameter type` module is named by its PORT widths, so an elaborated
    // instance whose type binding changes only its INTERNALS (a local struct
    // over the type parameter) gets the same name as the defaults-only
    // definition body and used to reuse it (#1866).  import_module re-imports
    // such a module from the elaborated instance.
    std::set<std::string> modules_from_definition_;
    bool type_bindings_differ_from_definition(const UHDM::module_inst* inst);
    const UHDM::module_inst* find_elab_instance(const UHDM::module_inst* def);
    // The elaborated instance whose CHILD CELLS import_module_hierarchy is
    // creating.  A port actual is imported there with `current_instance`
    // null (the body import has returned), so a type-parameter typespec met
    // in one -- a struct member declared over `parameter type` -- had no
    // instance to resolve its binding against.
    const UHDM::module_inst* hier_instance_ = nullptr;

    // Context signedness (LRM §11.8.1): an unsigned context-determined operator
    // forces every operand — including a signed sub-expression — to be treated
    // as unsigned (zero-extended).  e.g. in `(a+b) + 3'd0` the unsigned `3'd0`
    // makes the whole expression, and the inner signed `a+b`, unsigned.  Reset
    // at self-determined boundaries (concats).
    bool expression_context_unsigned = false;

    // Init values computed by the interpreter (maps wire to constant value)
    // Used to resolve cross-process init dependencies (e.g., initial x = gen.x
    // where gen.x was computed by an earlier interpreter-based initial block)
    std::map<RTLIL::Wire*, RTLIL::Const> interpreter_init_values;

    // Loop variable values for unrolling
    std::map<std::string, int> loop_values;
    
    // Track accumulator values across loop iterations
    // Maps variable name to the current accumulated value
    std::map<std::string, RTLIL::SigSpec> loop_accumulators;
    
    // Current condition for conditional memory writes
    RTLIL::SigSpec current_condition;
    
    // UHDM design for accessing module definitions
    UHDM::design* uhdm_design = nullptr;
    
    // Context for handling async reset (maps signal name to temp wire)
    std::map<std::string, RTLIL::Wire*> current_signal_temp_wires;

    // Track current signal values during combinational always block processing
    // Maps signal name to its current SigSpec value (for task/function inlining)
    std::map<std::string, RTLIL::SigSpec> current_comb_values;

    // Maps hierarchical wire name to short VpiName (e.g., "foo.y" → "y") for named begin block variables
    std::map<std::string, std::string> comb_value_aliases;

    // Current combinational process pointer (non-null during import_always_comb statement processing)
    RTLIL::Process* current_comb_process = nullptr;

    // The case tree a DYNAMIC packed write folds the in-flight value from
    // (case_inflight_value) when current_comb_process is null -- the
    // async-reset always_ff path imports its clocked arm with that pointer
    // unset (setting it would re-route function/task calls and break flags
    // through the comb machinery), so a second `arr[j] <= v` in a sibling
    // `if` chained onto the REGISTERED value and discarded the first write.
    RTLIL::CaseRule* ff_inflight_fold_root_ = nullptr;
    // Cases whose if / else arms are being imported right now (outermost
    // first): their already-emitted sibling switches are not reachable from
    // the root until the enclosing switch is attached, after the arm.
    std::vector<RTLIL::CaseRule*> fold_enclosing_cases_;

    // Struct typespec of the function return value currently being inlined, so
    // process_stmt_to_case can map `funcname.field = ...` (a hier_path LHS) to
    // the right slice of the result wire.  Set by generate_function_process
    // around its process_stmt_to_case call; null for non-struct returns.
    const UHDM::struct_typespec* current_func_return_struct_ts = nullptr;

    // Tracks descending priority for $print/$check cells (like genrtlil.cc's last_effect_priority)
    int last_effect_priority = 0;
    
    // Track sync assignment targets for proper if-else handling
    std::map<std::string, RTLIL::Wire*> sync_assignment_targets;
    
    // Track assert enable wires created during process import
    std::vector<RTLIL::Wire*> current_assert_enable_wires;
    
    // Track current process context for assertions
    bool in_always_ff_context = false;

    // Set while importing a bit/part-select that is a WRITE TARGET (LHS) whose
    // index we want to fold via current_comb_values.  import_bit_select then
    // resolves the INDEX through the read-map (so `arr[idx]` with a block-local
    // constant idx becomes a static slice) but keeps the BASE as the target wire
    // — it must NOT redirect the base to its in-flight blocking VALUE (that redirect
    // is only correct for a RHS read; on an LHS it would make the write target a
    // constant and drop the write).
    bool comb_lhs_keep_base = false;
    // Set while an assignment's LHS is imported: a WRITE TARGET must resolve
    // to its wire, never to the in-flight VALUE a same-name read would get
    // (ff_blocking_temps in an always_ff body).
    bool importing_write_target = false;
    // Set while import_assignment_comb imports a BLOCKING assignment, so the
    // emission helpers it reaches (emit_comb_assign and the bit-select early
    // returns) can record the write into ff_blocking_temps in an always_ff
    // body; a non-blocking write leaves it false and is never recorded.
    bool ff_current_assign_blocking_ = false;
    // While unrolling a comb for-loop whose body contains `break`, the 1-bit
    // flag wire for the CURRENT iteration; the vpiBreak handler drives it to 1
    // under the branch conditions that reach the break, so the post-loop value
    // of the loop variable can be built as a priority mux (CVA6 pmp.sv
    // `for (i…) … break;  if (i == NrPMPEntries) …`).
    RTLIL::SigSpec current_break_flag;
    // One flag wire per `break` SITE met so far in the current iteration
    // (default 0 in the root case, 1 only in the site's own arm, so its
    // final value is exactly "this site fired").  The statements that follow
    // a break-containing statement in the same block run behind the
    // negation of their OR; the shared flag above cannot serve there, since
    // its final value also includes breaks inside the guarded statements.
    std::vector<RTLIL::SigSpec> current_break_sites;

    // When true, suppress current_comb_values read/write so that
    // always_ff body processing uses original register values (NB semantics)
    bool in_always_ff_body_mode = false;
    // The CaseRule whose statements are being imported (null at the root
    // case).  A function call with OUTPUT arguments inlined from an
    // expression inside an if/case arm must write those arguments into
    // THIS arm, not unconditionally into the root case.
    RTLIL::CaseRule* active_comb_case_ = nullptr;
    // Set by a `return` inside an inlined task/void-function body
    // (inline_task_body_comb) so subsequent statements in the same block are
    // skipped — `assign x=1; return; assign x=2;` must keep x=1 not x=2
    // (VoidFunction2Returns).  Reset at each import_tf_call_comb entry.
    bool tf_call_returned = false;
    // Set while evaluating a typespec RANGE bound (a compile-time constant
    // context): forces import_operation to constant-fold all-const operations
    // such as `NumScrmblBlocks-1` so get_width_from_typespec reads a literal
    // width even outside loop/function/genscope contexts.
    bool force_const_fold = false;

    // Blocking (`=`) temps assigned within the current always_ff body, mapped
    // to their `$0\<sig>` next-value temp wire.  In always_ff body mode reads
    // consult this so a blocking temp read same-cycle (e.g.
    // `current_pc = reg_next_pc; reg_pc <= current_pc;`) sees the in-flight
    // combinational value instead of the stale registered \<sig>.  Populated
    // in program order during body processing; non-blocking (`<=`) register
    // targets are NOT added, so their reads still see original values.
    std::map<std::string, RTLIL::SigSpec> ff_blocking_temps;

    // Names of block-local variables that create_block_local_wires() actually
    // promoted to a fresh module wire (it SKIPS a var whose name already
    // collides with a module signal — that var must keep a scoped wire).  The
    // begin-block handlers reuse a pre-existing simple-named wire ONLY when its
    // name is here, so a block-local shadowing a module var (asgn_expr_sv,
    // scopes) is not wrongly aliased to that module signal.
    std::set<std::string> block_local_promoted;
    // The UHDM variable object behind each promoted block-local wire: a
    // bit_select on a block-local carries NO Actual_group, so the dynamic
    // writers' by-name lookups (module-level Nets / Variables) miss its
    // packed dims (`slot_t [N-1:0] slots;` inside an always_comb — the
    // element clear was applied at the whole-array width).
    std::map<std::string, const UHDM::any*> block_local_var_objs;
    // The promoted wire of EACH block-local variable object: two begin
    // blocks of one process may declare same-named locals of different
    // widths (CVA6 csr_regfile's `automatic logic [3:0] index` and
    // `automatic logic [11:0] index`), and a name-keyed lookup hands the
    // second one the first one's wire.
    std::map<const UHDM::any*, RTLIL::Wire*> block_local_var_wire_;
    // Which PROCESS promoted each block-local name.  Two always_comb blocks
    // that each declare `automatic logic next_c` are separate variables: a
    // shared `\next_c` wire is driven by every one of them (PeakRDL register
    // files have dozens), and one unconditional block then collapses the wire
    // onto its own source — in Caliptra's sha3_reg that made 20 field latches
    // drive the module's `hwif_in` INPUT port (26 driver-driver conflicts).
    // A later process promoting the same name gets its own `name$N` wire.
    std::map<std::string, int> block_local_wire_epoch;
    int block_local_epoch = 0;

    // Initial (pre-assignment) wires of function block-local variables.  A
    // local read on a control path where it was never assigned would leave
    // these bits undriven; drive_undriven_func_locals() drives exactly those
    // bits (and no others — never masking a real dropped driver) with X once
    // the enclosing module is fully built.
    std::vector<RTLIL::Wire*> pending_func_local_inits;
    void drive_undriven_func_locals();

    // Value map a process RHS read should consult: in always_ff body mode use
    // the blocking-temp map (registers keep their original value); otherwise
    // the comb-value tracking map; null when not inside a process.
    const std::map<std::string, RTLIL::SigSpec>* comb_read_map() const {
        if (!current_comb_process) return nullptr;
        return in_always_ff_body_mode ? &ff_blocking_temps : &current_comb_values;
    }
    // The map a branch import snapshots / merges: the blocking-temp map in
    // an always_ff body, the comb value map otherwise.
    std::map<std::string, RTLIL::SigSpec>& branch_vals() {
        return (in_always_ff_body_mode || in_always_ff_context) ? ff_blocking_temps
                                                                : current_comb_values;
    }

    // Set when the current if-chain is inside a `priority if` / `unique if`
    // SV statement.  The qualifier on the outermost `if_else` is the only
    // one Surelog records; nested else-if levels need the same `\full_case`
    // (and `\parallel_case` for unique) attribute to suppress latch
    // inference in `proc_dlatch`.
    //   0 = no qualifier active
    //   vpiUniqueQualifier (1) = unique
    //   vpiPriorityQualifier (2) = priority
    int current_if_qualifier = 0;
    
    // Function call stack for recursive function support
    FunctionCallStack function_call_stack;
    
    // Instance counter for generating unique function instance IDs
    int function_instance_counter = 0;

    // Memory arrays that are used only inside combinational (always @*) blocks.
    // These are expanded to individual element wires rather than $memory objects
    // so that write-then-read semantics within the same always @* block work correctly.
    std::set<std::string> comb_only_arrays;

    // Names of arrays that appear as a whole (not bit-selected) on either side
    // of any assignment.  When set, the LHS/RHS handler can't currently route
    // a per-element split, so we keep the legacy single-wire fallback.  Pure
    // bit_select / var_select access patterns can safely flatten to per-element
    // wires (matching the Verilog frontend).
    std::set<std::string> whole_array_accessed_names;
    // Arrays accessed (read or written) inside a CLOCKED always block of the
    // current module -- the only place a 1-bit element array is worth a
    // width-1 $mem (see is_memory_array's 1-bit branch).
    std::set<std::string> clocked_access_arrays;
    // Arrays whose ELEMENTS appear as INSTANCE port actuals
    // (`.rd_data_o(pmp_addr[i])`, `.counter_val_o(mhpmcounter[N])`): an
    // instance output cannot drive a $memory or a collapsed wire — these
    // must materialize as per-element wires.  Filled per module alongside
    // comb_only_arrays.
    std::set<std::string> inst_elem_written_arrays;
    // Base names of every element select (`a[i]`, `a[i][j]`) inside an
    // expression, looking THROUGH concatenations: an instance actual
    // `{state_done_buf[1], state_done_buf[0]}` (aes_core's prim_buf on the
    // masked state) writes the array's elements just like a bare `a[i]`.
    static void collect_elem_select_bases(const UHDM::any* e,
                                          std::set<std::string>& out);

    // Arrays an always_ff with an ASYNCHRONOUS reset clears wholesale in its
    // reset branch (`if (!rst_n) for (i) mem[i] <= '0;`).  An RTLIL $memwr port
    // is clocked, so that fill is not expressible as a memory write at all:
    // attaching it to the reset sync rule makes yosys bail ("Async reset causes
    // memory write"), and on the clock rule async2sync gates it straight back
    // off.  Both reference frontends answer by demoting the array to registers
    // ("Replacing memory \mem with list of registers"), and so do we — without
    // it the fill is silently dropped, the port emitted with EN tied to 0, and
    // the memory simply never clears.
    std::set<std::string> async_reset_filled_arrays;

    // Arrays (incl. unpacked-array ports) whose ELEMENTS are written
    // individually — by a process (`arr[i] <= …` in an always block, incl. a
    // genvar-for-loop of always_ff each writing one element) or by a per-
    // element continuous assign (`assign arr[i] = …`).  For such an array the
    // per-element wires are the write targets, so a whole-array flat alias must
    // be assembled FROM the elements (flat ← element).  When the array is
    // instead written AS A WHOLE (`assign q_o = q`), it is NOT in this set and
    // the elements are read-aliases of the flat wire (element ← flat).  Consumed
    // both by the array_var/array_net flat-alias path and by import_port's
    // unpacked-array OUTPUT-port element aliasing.  Populated per module (before
    // ports are imported) by collect_proc_elem_written().
    std::set<std::string> proc_elem_written;
    // Every base name the SOURCE assigns in the module being imported (any
    // procedural / continuous LHS, any child instance output actual),
    // collected by collect_proc_elem_written() alongside proc_elem_written.
    // Wires named here get `(* uhdm_src_lhs *)` so a sweep can tell an
    // undriven net the RTL never assigns (the CLAUDE.md source-class table)
    // from a driver the reader dropped.
    std::set<std::string> src_lhs_names;
    // Largest CONSTANT size each dynamic array is allocated with in the
    // module (`a = new[N]`, `a = new[N](src)`), collected alongside
    // src_lhs_names.  A dynamic array has no static size (its range is
    // `[0:unsized]`); the reader models it as a fixed array of this many
    // elements.  Absent: never allocated with a constant size.
    std::map<std::string, int> dyn_array_new_size;
    // unpopulated_dyn_array_read() verdict per array_var (empty = may hold
    // elements); cleared with dyn_array_new_size.
    std::map<const UHDM::any*, RTLIL::SigSpec> unpopulated_dyn_cache_;
    // A MODULE-level for-loop variable that nothing reads outside a `for`
    // over that same variable: its post-loop value is dead, so the process
    // must not write it (issue #1742).  Keyed by (module definition, name).
    std::map<std::pair<const UHDM::any*, std::string>, bool> loop_var_dead_cache_;
    // Per module definition: the names read somewhere outside a `for` over
    // that same name.  One walk of the module answers loop_var_dead() for
    // every name (a walk per name was 38% of read_uhdm on Earlgrey).
    std::map<const UHDM::any*, std::set<std::string>> loop_var_live_;
    // The tasks extract_assigned_signals() is walking into: a recursive call
    // is not entered again.
    std::set<const UHDM::any*> extract_tasks_open_;
    // Every elaborated scope, for confine_listener_to_scope().
    std::vector<const UHDM::any*> elab_scopes_;
    bool elab_scopes_built_ = false;
    void confine_listener_to_scope(UHDM::UhdmListener& l, const UHDM::any* scope);
    bool loop_var_dead(const UHDM::any* loop, const std::string& name);
    // Names loop_var_dead() found dead, per RTLIL module; their leftover
    // writes and wires are removed by finalize_dead_loop_vars().
    dict<RTLIL::Module*, std::set<std::string>> dead_loop_vars_;
    void finalize_dead_loop_vars();
    // Initial-block interpreter statement budget.  A nested compile-time
    // loop is capped per loop (100k) but not in total: Icarus ivtest
    // pow_reg_signed interpreted 65535 x 127 iterations (its `disable` exit
    // needs real arithmetic the interpreter lacks) for 50+ s.  Past the
    // budget the block is abandoned and ignored with a warning.
    static constexpr int64_t kInterpStepBudget = 4000000;
    int64_t interp_steps_ = 0;
    bool interp_budget_exceeded_ = false;
    // The sync / comb initial paths UNROLL loops into netlist cells, which
    // costs far more per statement (~7 KB): a 3000 x 3000 `acc = acc + 1`
    // block was OOM-killed.  Same discard rule, a smaller budget.
    static constexpr int64_t kUnrollStepBudget = 50000;
    int64_t unroll_steps_ = 0;
    bool initial_unroll_over_budget() {
        if (interp_budget_exceeded_) return true;
        if (++unroll_steps_ > kUnrollStepBudget) interp_budget_exceeded_ = true;
        return interp_budget_exceeded_;
    }
    // Statement budget of ONE process import (every process, not only an
    // initial).  Unrolling loops and inlining calls has no other bound: nvc
    // access9 unrolls 1000 x 100 iterations each inlining a procedure, and
    // ashenden ch_19's servers recurse twice per call -- read_uhdm ran for
    // hours.  Past the budget the import throws, and import_module reports
    // the process as an error (it would never have finished).
    static constexpr int64_t kProcessStepBudget = 1000000;
    // Statement budget of one outermost compile-time function evaluation
    // (evaluate_function_call); see there.
    static constexpr int64_t kFevalStepBudget = 2000000;
    int64_t feval_steps_ = 0;
    bool feval_over_budget_ = false;
    int64_t process_steps_ = 0;
    // Counted only while a process import runs (ProcessBudgetScope at its
    // call sites, each inside a catch): statements imported for anything
    // else must never accumulate into a throw nobody catches.
    bool process_budget_armed_ = false;
    struct ProcessBudgetScope {
        UhdmImporter* im; bool saved;
        explicit ProcessBudgetScope(UhdmImporter* i) : im(i), saved(i->process_budget_armed_) {
            im->process_steps_ = 0; im->process_budget_armed_ = true;
        }
        ~ProcessBudgetScope() { im->process_budget_armed_ = saved; }
    };
    // True when import_always will rewrite this VHDL process into an
    // edge-triggered always block (lower_vhdl_edge_process).
    bool vhdl_process_lowers_to_edge(const UHDM::process_stmt* p);
    bool vhdl_eval_param_expr(const UHDM::any* e, bool& v);
    bool vhdl_const_lhs_bits(const UHDM::any* lhs, std::string& wire_name, std::vector<int>& bits, int& width);
    void apply_vhdl_part_mask(const std::set<RTLIL::Process*>& procs,
                              const std::map<std::string, std::set<int>>& mask);
    // A port wire of this name already exists in the module being imported.
    bool is_port_array_wire(const std::string& name) {
        RTLIL::Wire* w = module ? module->wire(RTLIL::escape_id(name)) : nullptr;
        return w && (w->port_input || w->port_output);
    }
    void count_process_step() {
        if (process_budget_armed_ && ++process_steps_ == kProcessStepBudget)
            throw std::runtime_error(stringf(
                "process too large to import: more than %lld statements after "
                "unrolling loops and inlining calls", (long long)kProcessStepBudget));
    }
    // A warning repeated per interpreted statement / loop iteration is
    // reported once per module.
    std::set<std::string> warned_once_;
    void warn_once(const std::string& msg) {
        if (warned_once_.insert(msg).second) log_warning("%s", msg.c_str());
    }

    // Element widths for function-local unpacked array_var instances.
    // Key: variable name (within the function evaluation scope).  Value: width
    // of one array element in bits.  Storage is flattened into the per-name
    // RTLIL::Const in `local_vars` so that `state[i]` indexes element `i` and
    // `state[i][j]` indexes bit `j` of element `i`.  Cleared per-call.
    std::map<std::string, int> array_local_element_widths;
    // Unpacked dimensions (size, low) outer->inner of a function-local
    // array_var, so `p[r][i]` on `int unsigned p [R][W]` addresses ELEMENT
    // (r-lo_r)*W + (i-lo_i), not bit i of element r.  Cleared per-call.
    std::map<std::string, std::vector<std::pair<int,int>>> array_local_unpacked_dims;
    // (low bound, element count) of a ONE-dimensional function-local
    // unpacked array_var: `reg [31:0] a[1:-1]` stores a[-1] in slot 0, and
    // an index outside the range writes nothing and reads X (LRM 7.4.6) --
    // a raw `idx * elem_w` offset dropped a[-1] and kept a[2] (ivtest
    // br_gh674).  Cleared per-call.
    std::map<std::string, std::pair<int,int>> array_local_1d_bounds;
    // Flat element slot of `idx` in a function-local array, or -1 when it
    // is outside a recorded 1-D range; idx itself when nothing is recorded.
    int array_local_slot(const std::string& name, int idx) const {
        auto it = array_local_1d_bounds.find(name);
        if (it == array_local_1d_bounds.end()) return idx;
        int slot = idx - it->second.first;
        return (slot < 0 || slot >= it->second.second) ? -1 : slot;
    }
    // Names declared as UNPACKED array locals (array_var) in the current
    // call.  A non-ANSI function's `reg [63:0] tbl [0:3];` (a tf_item
    // declaration) reaches the body with its bit_selects UNBOUND -- no
    // Actual_group -- so the select sites cannot ask the UHDM object what
    // it is; they ask this set.
    std::set<std::string> array_local_unpacked_names;
    // Declare one function-local variable (block- or function-scope): compute
    // its storage width, register unpacked / packed element geometry.
    int declare_function_local(const UHDM::any* var, std::map<std::string, RTLIL::Const>& scope_vars);
    // Declared width of each block-local variable, so a whole-variable
    // assignment is sized to the DECLARATION (`reg [3:0] v; v = 0;` stays 4
    // bits, not the 64-bit literal).  Cleared per-call.
    std::map<std::string, int> local_declared_widths;
    // Flat element index of `indices` against `dims`; false when the
    // count differs or an index is out of range.
    static bool flat_unpacked_index(const std::vector<std::pair<int,int>>& dims,
                                    const std::vector<int>& indices, int& flat);
    
    // Get current function context for constant propagation (top of stack)
    FunctionCallContext* getCurrentFunctionContext() {
        return function_call_stack.current();
    }

    // Collects module-level bit-select writes that occur during compile-time
    // function evaluation (e.g. side-effects on output regs inside functions).
    // Key = unescaped signal name, value = per-bit integer (0/1, -1 = unset).
    std::map<std::string, std::vector<int>> const_eval_module_writes;
    RTLIL::SigSpec current_ff_clock_sig;
    RTLIL::SigSpec current_ff_iff_cond;   // `@(posedge clk iff cond)`: the qualifier, 1 bit, guards the body
    // For multi-edge always blocks (`always @(posedge a, negedge b)`):
    // all edge triggers, one entry per `(signal, posedge?)` pair.
    // Used by `$print` / `$check` emission to build multi-bit `TRG`
    // and per-bit `TRG_POLARITY`.  Empty otherwise; populated alongside
    // `current_ff_clock_sig` during always_ff sensitivity-list parsing.
    std::vector<std::pair<RTLIL::SigSpec, bool>> current_ff_edges;

    // Temporary wires for combinational processes
    std::map<const UHDM::expr*, RTLIL::Wire*> current_temp_wires;
    std::map<const UHDM::expr*, RTLIL::SigSpec> current_lhs_specs;
    // Per-process temp wires keyed by SIGNAL NAME.  A signal written by
    // several processes gets a dedup-bumped temp ("$1\sig", "$2\sig", …) in
    // the later ones, so a module-wide `module->wire("$0\" + name)` lookup
    // silently lands on ANOTHER process's temp and orphans the write (CVA6
    // decoder exception_handling's `instruction_o.ex = ex_i` default was
    // dropped that way).  Populated alongside current_temp_wires; consult via
    // find_own_temp_wire().
    std::map<std::string, RTLIL::Wire*> comb_signal_temp_map;
    RTLIL::Wire* find_own_temp_wire(const std::string& signal_name);
    RTLIL::Wire* find_loop_var_wire(const std::string& var_name);
    RTLIL::Wire* find_own_ranged_temp_wire(const std::string& signal_name,
                                          int offset, int width);
    void record_comb_partial_write(const RTLIL::SigSpec& lhs, const RTLIL::SigSpec& rhs);
    
    // Memory write handling for synchronous processes
    struct MemoryWriteInfo {
        RTLIL::IdString mem_id;
        RTLIL::Wire* addr_wire;
        RTLIL::Wire* data_wire;
        RTLIL::Wire* en_wire;
        int width;
    };
    std::map<std::string, MemoryWriteInfo> current_memory_writes;
    // BLOCKING memory writes already imported in the CURRENT always block
    // (control-wire path), in program order, for a later read of the same
    // memory in that block -- see bypass_pending_blocking_mem_writes.
    struct InflightMemWrite {
        RTLIL::IdString mem_id;
        RTLIL::SigSpec addr, data, en;   // the write port's control wires
    };
    std::vector<InflightMemWrite> inflight_blocking_memwr_;
    // When a memory has MORE THAN ONE write statement in the same always block
    // (e.g. a dual-port RAM: `if (wren_a) mem[a]<=da;  if (wren_b) mem[b]<=db;`)
    // each write needs its own RTLIL write port — keying only by memory name
    // collapses them into one muxed port and silently drops a write.  This map
    // gives each write statement (keyed by its LHS bit_select node) its own
    // addr/data/en wire set; body import prefers it over current_memory_writes.
    std::map<const UHDM::any*, MemoryWriteInfo> current_memory_writes_by_lhs;
    // Collect the LHS bit_select node of every memory-write statement, grouped
    // by memory name in source order (mirrors scan_for_memory_writes).
    void collect_memory_write_lhs(const UHDM::any* stmt,
        std::map<std::string, std::vector<const UHDM::any*>>& out,
        RTLIL::Module* module);
    
    // Track memory writes for process generation (like Verilog frontend)
    struct ProcessMemoryWrite {
        RTLIL::IdString mem_id;
        RTLIL::SigSpec address;
        RTLIL::SigSpec data;
        RTLIL::SigSpec condition;  // Enable condition
        int iteration;  // For unrolled loops
        // A write to PART of the word (`mem[i][j][b]` on a multi-dimensional
        // memory): data is placed at slice_lo and only those bits are enabled.
        // slice_w == 0 means the whole word.
        int slice_lo = 0;
        int slice_w = 0;
        // A BLOCKING write (`mem[a] = d;` inside a clocked block): a later
        // read of the memory in the same block must see it (see
        // bypass_pending_blocking_mem_writes).
        bool blocking = false;
    };
    std::vector<ProcessMemoryWrite> pending_memory_writes;
    RTLIL::SigSpec bypass_pending_blocking_mem_writes(const RTLIL::IdString& mem_id,
                                                      const RTLIL::SigSpec& addr,
                                                      RTLIL::SigSpec rd);
    
    // Base names of UNPACKED arrays whose ELEMENTS this process writes with
    // a non-constant / loop-variable index (`for (c) arr[c] = src[c%N];`).
    // extract_assigned_signals deliberately SKIPS those writes (they are
    // lowered per-element later), so nothing registers a temp for them.  If
    // the same process ALSO writes a FIELD of one concrete element
    // (`arr[N-1].f = 1'b1`), that field write would own a standalone ranged
    // temp + sync update while the whole-element write is emitted straight
    // onto the wire — two drivers on one wire, which `proc` reconciles by
    // ALIASING, so the field write leaked back into the copy's SOURCE array.
    // Recorded here so import_always_comb can promote such an element to a
    // FULL-width temp that both writes share.
    // Names the CURRENT generate scope's own processes assign.  A gen-scope
    // net-declaration initializer (`reg [7:0] r = 8'h00;` inside `generate`)
    // is emitted as a constant `connect` on the assumption that such a net has
    // no FF driver.  That is false whenever the same scope has an always block
    // driving it: the constant becomes a SECOND driver, `opt` resolves it in
    // favour of the constant, and the flop plus everything behind it is
    // deleted.  verilog-axis / -ethernet / -pcie declare every register that
    // way, so `axis_register` came out with ZERO cells.
    // Resolve a BARE name (as extract_assigned_signals / a select records it)
    // to the wire that holds it, trying the enclosing generate scopes first.
    // Inside a generate scope the wire is `<gen path>.<name>`; a bare
    // module->wire() lookup returns null there.
    RTLIL::Wire* scoped_wire(const std::string& bare_name);
    std::string scoped_assigned_name(const std::string& nm);
    RTLIL::SigSpec import_struct_param_indexed_member(
        const UHDM::parameter* base_param, const UHDM::any* sel_elem,
        const std::string& member_name, const UHDM::module_inst* mi,
        const std::map<std::string, RTLIL::SigSpec>* input_mapping);
    // Same, for the RTLIL memory a gen-scope array was registered under.  The
    // generate is replicated, so a memory declared in one gets a scoped name —
    // two iterations would otherwise collide on a single bare memory.
    RTLIL::IdString resolve_mem_id(const std::string& bare_name);
    void create_memory_from_array(const UHDM::array_net* uhdm_array,
                                  const std::string& name_override);

    std::set<std::string> gen_scope_proc_written;

    std::set<std::string> dyn_elem_write_arrays;

    struct AssignedSignal {
        std::string name;
        const expr* lhs_expr;  // The full LHS expression (could be part select)
        int msb = -1;
        int lsb = -1;
        bool is_part_select = false;
        // LHS expressions of loop-body / runtime-indexed writes whose exact
        // bits are unknowable at scan time (lhs_expr was nulled).  The comb
        // written-bits scan bounds a struct-member path among them to the
        // whole MEMBER instead of the whole wire (dma `hw2reg.sha2_digest[i]
        // .d` — a full-wire update conflicted with the prim_intr_hw instance
        // outputs driving hw2reg.intr_state.*.d).
        std::vector<const expr*> loop_lhs_exprs;
    };

    // Track pending sync assignments to merge multiple updates to same signal
    std::map<RTLIL::SigSpec, RTLIL::SigSpec> pending_sync_assignments;
    // Write-order stamp per pending_sync_assignments key.  The map iterates in
    // SigSpec collation order, not source order, so overlapping keys (a whole
    // `\v_reg` write after per-bit `\v_reg [1]`/`[0]` writes) could not be
    // reconciled at drain time — each became its own conflicting sync update
    // and `proc` collapsed the register.  pending_inflight() resolves every
    // bit to the LATEST covering write.
    std::map<RTLIL::SigSpec, uint64_t> pending_sync_seq;
    // In-flight values of BLOCKING (`=`) writes in the legacy sync path, by
    // wire name, so a later RHS in the same process reads the new value
    // (`rd_ptr_temp = rd_ptr_reg + 1; rd_ptr_reg <= rd_ptr_temp;`).
    // Cleared with pending_sync_assignments.
    std::map<std::string, RTLIL::SigSpec> sync_blocking_values;
    uint64_t pending_sync_seq_ctr = 0;
    void note_pending_sync(const RTLIL::SigSpec& lhs);
    void flush_pending_sync(RTLIL::SyncRule* sync);
    int while_static_bound(const UHDM::any* cond);
    int case_context_width(const UHDM::case_stmt* cs);
    // Context width of a port actual: an OPERATION on an INPUT port takes the
    // formal's width (YosysHQ/yosys#6629); 0 = self-determined.
    int port_actual_context_width(const UHDM::any* hc, RTLIL::Cell* cell, const std::string& port_name);
    // Context width of a parameter's RHS: its declared type's width when it
    // has one and the RHS is an operation; 0 = self-determined.
    int typed_param_context_width(const UHDM::any* param, const UHDM::any* rhs);
    bool struct_member_slice_of_ref(const UHDM::any* base_ref, const std::string& field,
                                    const UHDM::struct_typespec* fallback_ts, int& off, int& width);
    RTLIL::SigSpec func_local_base_for_select(const std::string& base_name,
                                              std::map<std::string, RTLIL::SigSpec>& input_mapping,
                                              const std::string& func_call_context,
                                              const std::map<std::string, int>& local_var_widths);
    RTLIL::SigSpec import_func_if_condition(const UHDM::any* cond_expr,
                                            std::map<std::string, RTLIL::SigSpec>& input_mapping);
    // The child instance whose parameter OVERRIDE actual is being evaluated
    // (set by the paramod signature builder and by import_parameter): names in
    // that actual are written in the child's PARENT scope, not the child's.
    const UHDM::module_inst* override_eval_child_ = nullptr;
    // Geometry of an unpacked-array assignment target for a concat RHS.
    bool unpacked_array_concat_geometry(const UHDM::operation* op, int& n, int& ew, bool& asc);
    // Index of the element an array reduction's `with` clause is mapping
    // (-1 outside one): `item.index`.
    int reduction_item_index_ = -1;
    bool unpacked_decl_geometry(const UHDM::any* decl, int& n, int& ew, bool& asc);
    bool param_assign_is_override(const UHDM::module_inst* inst, const std::string& pname, const UHDM::any* rhs);
    void import_while_stmt_comb(const UHDM::while_stmt* ws, RTLIL::CaseRule* case_rule);
    void import_do_while_stmt_comb(const UHDM::do_while* dw, RTLIL::CaseRule* case_rule,
                                   RTLIL::Process* proc = nullptr);
    void import_cond_loop_comb(const UHDM::any* cond_expr, const UHDM::any* body,
                               const UHDM::any* src, RTLIL::CaseRule* case_rule);
    RTLIL::SigSpec pending_inflight(const RTLIL::SigSpec& lhs);
    // Canonical bits for overlap detection between pending sync writes: an
    // expanded unpacked array has one flat wire `\arr` and per-element wires
    // `\arr[k]` tied together by a `connect` (element <- flat, or flat <-
    // element when the elements are driven individually).  A field write
    // `arr[k].f <= 0` keys the element wire and `arr <= next` keys the flat
    // one; bit identity never sees them overlap, and both end up as separate
    // $dff drivers of the same bits (RSD DCacheMissHandler.mshr: 18 driver
    // conflicts).  Every bit of the alias TARGET maps to its SOURCE bit, so
    // both writes compare -- and are flushed -- on the same bits.
    RTLIL::SigBit sync_canon(const RTLIL::SigBit& bit);
    RTLIL::Module* sync_canon_mod_ = nullptr;
    size_t sync_canon_nconn_ = 0;
    dict<RTLIL::SigBit, RTLIL::SigBit> sync_canon_map_;
    
    // Current loop variable substitutions for unrolling
    std::map<std::string, int64_t> current_loop_substitutions;
    
    // Track if we're currently processing an initial block
    bool in_initial_block = false;

    // Compile-time function evaluator (evaluate_function_stmt) loop control:
    // set by a `break`/`continue` statement, checked/cleared by the enclosing
    // loop and begin-block so a `while`/`for`/`repeat` in a function body can
    // exit/skip early (BreakWhile/ContinueWhile/...).
    bool func_loop_break_ = false;
    bool func_loop_continue_ = false;

    // Counter for generating unique unnamed block names
    int unnamed_block_counter = 0;

    // Track initial block assignments per signal to handle duplicates from generate unrolling.
    // Each entry points to the *emitted* driver — either an STa-only init
    // process (for constant RHS) or an index into module->connections_ (for
    // a module-level continuous assignment, used for non-constant RHS).
    struct InitAssignInfo {
        RTLIL::Process* init_proc;   // Non-null when driver is an STa-only init process
        int connect_idx;             // >=0 when driver is a module->connect entry, else -1
        bool from_generate_scope;
    };
    std::map<std::string, InitAssignInfo> initial_signal_assignments;
    
    UhdmImporter(RTLIL::Design *design, bool keep_names = true, bool debug = false);
    
    // Main import functions
    void import_design(UHDM::design* uhdm_design);
    void import_module(const UHDM::module_inst* uhdm_module);
    // Populate proc_elem_written for `uhdm_module`: names of arrays whose
    // elements are written individually (per-element process or continuous
    // assign, recursing through generate scopes).  Called before ports/vars/
    // nets are imported so import_port can choose the flat/element alias
    // direction for an unpacked-array output port.
    void collect_proc_elem_written(const UHDM::module_inst* uhdm_module);
    void import_module_hierarchy(const UHDM::module_inst* uhdm_module, bool create_instances = true);
    void import_port(const UHDM::port* uhdm_port, int positional_idx = 0);
    void import_net(const UHDM::net* uhdm_net, const UHDM::instance* inst = nullptr);
    void import_process(const UHDM::process_stmt* uhdm_process);
    // Design-wide final pass: size-match every process action's RHS to its LHS
    // so an unresolved-signal short/empty RHS can't crash yosys proc_prune.
    void finalize_process_action_widths();
    void merge_memwr_syncs();
    void finalize_dead_selfhold_defaults();
    void tie_unwritten_func_locals();
    // An async-reset always_ff that writes ONE slice of a vector
    // (`q[i] <= ...` per generate iteration) gets a temp as wide as the
    // whole vector plus a full-width hold default, so N such blocks cost N*N
    // bits and `proc` ran out of memory on 15,000 of them (#1842).  Each is
    // recorded here when created and narrowed to its slice afterwards, where
    // nothing outside the slice (other than the hold default) refers to it.
    struct AsyncSliceTemp {
        std::string module, process, temp, signal;
        int offset, width;
    };
    std::vector<AsyncSliceTemp> async_slice_temps_;
    void narrow_async_slice_temps();
    // `(* uhdm_port_resized = "<port>:<actual width> ..." *)` on an instance
    // cell whose port actual differs in width from the port (implicit
    // extension or truncation, done by `hierarchy` or by the reader's
    // narrow-output widening).  An explicit pad / cast in the source matches
    // the port width and is not marked -- checkrtl's portwidth rule reports
    // only marked ports (#1843).  Every module this read creates also gets
    // `(* uhdm_ports_marked = 1 *)`, so the checker can tell "imported here,
    // nothing resized" from "read by another frontend".
    void mark_port_resized(RTLIL::Cell* cell, const std::string& port, int actual_w);
    // `.data_i('{default: V})` on an unpacked-array formal: every element
    // gets V at the element width (#1926).  Empty when not that shape.
    RTLIL::SigSpec port_default_pattern_actual(const UHDM::port* port, int port_w,
                                               const UHDM::module_inst* inst = nullptr);
    // The actual of `port_name` on instance `inst` as written in its parent's
    // DEFINITION (AllModules) view, or nullptr.
    const UHDM::any* definition_view_port_actual(const UHDM::module_inst* inst,
                                                 const std::string& port_name);
    void mark_implicit_port_resizes();
    // Modules present before this read_uhdm started (set by import_design).
    pool<RTLIL::Module*> preexisting_modules_;
    void finalize_unwritten_ff_holds();
    void drop_init_procs_driven_by_instances();
    // Per-module comb signals PROVEN write-before-read on every path of
    // their always_comb (definite-assignment prescan) — their held value is
    // never observed in-process, so threading-mux fallback legs reading the
    // raw wire are dead and the self-hold default may become X.
    std::map<RTLIL::Module*, std::set<std::string>> comb_ssa_safe_;
    void prescan_write_before_read(const UHDM::any* stmt);
    void import_continuous_assign(const UHDM::cont_assign* uhdm_assign);
    // XMR read resolution: expose `sig` as an output port of `cell`'s child
    // module and wire it to the parent's `\<inst>.<sig>` reader (github #450).
    void resolve_xmr_read(RTLIL::Module* mod, RTLIL::Cell* cell, const std::string& sig);
    RTLIL::Wire* resolve_xmr_write(RTLIL::Module* mod, RTLIL::Cell* cell, const std::string& sig);
    void import_instance(const UHDM::module_inst* uhdm_inst);
    // Unpacked-array dims of `arr` (an array_net / array_var), outermost
    // first, as (size, ascending); empty when it is not such an array.
    std::vector<std::pair<int,bool>> array_object_dims(const UHDM::any* arr, const UHDM::any* scope);
    // Positional association of an array actual to an array formal (#2053).
    void positional_array_actual(const UHDM::module_inst* child, const std::string& port_name,
                                 const UHDM::any* high_conn, RTLIL::SigSpec& conn);
    bool slice_instance_array_actual(const UHDM::module_inst* uhdm_inst, const std::string& inst_name,
                                     const std::string& port_name, RTLIL::Cell* cell, RTLIL::SigSpec& actual);
    void import_ref_module(const UHDM::ref_module* ref_mod);
    void create_parameterized_modules();
    void import_parameter(const UHDM::any* uhdm_param);
    // Re-evaluate a param_assign whose elaborated Rhs is a value-carrying
    // var STAMP (packed_array_var / struct_var) from the DEF-side original
    // expression — Surelog stamps garbage clone values for gen-scope
    // localparams derived from struct-member array elements
    // (fpnew_top's FmtUnitTypes = Implementation.UnitTypes[opgrp]).
    RTLIL::SigSpec reeval_stamped_param_assign(const UHDM::param_assign* pa);
    // Fold an interface-port parameter member (`sub.CFG.HSK.DLY`) to a constant
    // by walking the hier_path's Actual_group chain — the element named after
    // the interface parameter (`CFG`) is bound directly to the `parameter`
    // object, so its struct value can be indexed by the trailing field chain
    // without locating the interface instance by name.  Empty on failure.
    RTLIL::SigSpec fold_iface_param_via_chain(const UHDM::hier_path* hp);
    // Evaluate an interface struct-PARAMETER field (`sub.CFG.BUS.DAT`) used as a
    // child instance's parameter value; "" on failure.  See uhdm2rtlil.cpp.
    std::string eval_iface_param_field(const UHDM::hier_path* hp,
                                       const UHDM::module_inst* child_inst);
    // Shared core of the above: resolve the interface + walk the CFG field path,
    // returning the resolved interface, the field value expr and its typespec.
    bool resolve_iface_param(const UHDM::hier_path* hp,
                             const UHDM::module_inst* child_inst,
                             const UHDM::interface_inst*& iface_out,
                             const UHDM::expr*& val_out,
                             const UHDM::typespec*& ts_out);
    // WHOLE-STRUCT interface parameter field (`man.CFG.BUS`, `man.CFG`): build a
    // constant SigSpec from the struct's field values (used by the interface
    // parameter-consistency assertions).  Empty SigSpec if not a resolvable
    // struct.
    RTLIL::SigSpec eval_iface_param_struct(const UHDM::hier_path* hp,
                                           const UHDM::module_inst* child_inst);
    // Recursively flatten a struct-parameter value expr (an assignment pattern)
    // to a constant SigSpec using its typespec (first member at MSB).
    RTLIL::SigSpec struct_param_to_sig(const UHDM::expr* val,
                                       const UHDM::typespec* ts);
    // BARE form `CFG.HSK.DLY` — an interface's own struct parameter substituted
    // into a signal width WITHOUT a modport prefix (pe[0] IS the parameter, not a
    // port).  Finds the interface via any of child_inst's interface ports; ""
    // on failure.  See uhdm2rtlil.cpp.
    std::string eval_bare_iface_param_field(const UHDM::hier_path* hp,
                                            const UHDM::module_inst* child_inst);
    // Recursively fold a scalar interface-localparam value expression to an int
    // in the interface-instance scope.  Handles the TCB-Lite localparam chain
    // (`BYT = CFG.BUS.DAT/8`, `OFF = $clog2(BYT)`): constants, refs to other
    // interface localparams, `CFG.x.y` struct fields, arithmetic and $clog2.
    bool eval_iface_local_const(const UHDM::interface_inst* iface,
                                const UHDM::any* ve, long& out);
    // Resolve `CFG.BUS.DAT` where the base is a struct-typed PARAMETER (Surelog
    // substitutes `sub.CFG` -> the interface's `CFG` parameter directly in an
    // elaborated port range like `[CFG.BUS.DAT-1:0]`); "" on failure.
    // *width_out (optional) gets the field's DECLARED width (bit -> 1,
    // int -> 32, ...) when determinable, so self-determined contexts (concat
    // selectors) don't see a 32-bit-inflated constant.
    std::string eval_param_struct_field(const UHDM::hier_path* hp,
                                        int* width_out = nullptr);
    // Width of a port from the AllModules DEFINITION's typespec (whose range
    // refers to the module's own parameter, resolvable via the RTLIL module's
    // parameter_default_values); <=0 if not found or not parameter-driven.
    int width_from_def_port(const std::string& def_name,
                            const std::string& port_name,
                            const UHDM::scope* inst);
    // Same, for a module-local VARIABLE (Surelog substitutes an override
    // hier_path into the elaborated var range, e.g. `[CFG_LSU.BUS.ADR-1:0]`, which
    // references a parent-scope param that can't resolve here; the definition's
    // range `[ADR-1:0]` refers to the module's own parameter instead).
    const UHDM::logic_typespec* def_elem_match_ts(const std::string& def_name,
                                                  const std::string& var_name,
                                                  const UHDM::typespec* elab_at);
    // The `wire`-keyworded form of the same declaration (`wire data_t [3:0]
    // arr`) puts the outer dims on a packed_array_typespec instead.
    const UHDM::packed_array_typespec* def_packed_array_match_ts(
        const std::string& def_name, const std::string& var_name,
        const UHDM::typespec* elab_at);
    // Expand an assignment-pattern node into its item list: a plain pattern
    // `'{a, b, c}` yields its operands, a replication `'{N{a, b}}` yields its
    // element list repeated N times, and anything else yields itself as the
    // single item -- so a caller walks rows and cells of a 2-D pattern the
    // same way whichever level the replication sits at.
    std::vector<const UHDM::any*> pattern_items(const UHDM::any* node);
    // The element wires of an UNPACKED array by name (`name[low]`,
    // `name[low+1]`, ...; the current generate scope first), flattened with the
    // low index at the LSB -- the same probe import_ref_obj uses for a
    // whole-array reference.  An unpacked array has no wire of its own, so a
    // select of one has to be resolved through these.
    bool unpacked_array_elems(const std::string& name, RTLIL::SigSpec& arr,
                              int& elem_w, int& low,
                              bool allow_flat_wire = false);
    // A select whose base is an EXPRESSION rather than a named signal: a
    // nameless bit_select / part_select whose Actual_group is the
    // concatenation (or constant) being sliced, which is how Surelog hands
    // over `{b, c}[9:6]`.  Returns true and the imported base when that is
    // the shape.
    bool select_on_expression_base(const UHDM::ref_obj* sel, RTLIL::SigSpec& base,
                                   const std::map<std::string, RTLIL::SigSpec>* input_mapping);
    void stamp_packed_attrs_from_def(RTLIL::Wire* wire,
                                     const std::string& def_name,
                                     const std::string& var_name,
                                     const UHDM::typespec* elab_at);
    int widen_from_def_elem_match(const std::string& def_name,
                                  const std::string& var_name,
                                  const UHDM::typespec* elab_at,
                                  const UHDM::scope* inst);
    int width_from_def_var(const std::string& def_name,
                           const std::string& var_name,
                           const UHDM::scope* inst);
    // True if `e` references (possibly nested in an operation) a ref_obj whose
    // name is a parameter present in the current RTLIL module's
    // parameter_default_values — i.e. a width we have actually resolved.
    bool expr_uses_resolved_param(const UHDM::any* e);
    // ref_obj resolutions currently on the stack.  A parameter whose value
    // resolves back to itself (directly or through a chain) otherwise recurses
    // until the process dies of stack exhaustion — CVA6 fpnew_top segfaulted
    // at ~53k frames of import_ref_obj/import_expression.
    std::set<const UHDM::any*> ref_obj_in_progress;

    // Package support
    void import_package(const UHDM::package* uhdm_package);
    void import_unit_parameters(const UHDM::design* uhdm_design);
    
    // Interface support
    void import_interface(const UHDM::interface_inst* uhdm_interface);
    void import_interface_instances(const UHDM::module_inst* uhdm_module);
    bool module_has_interface_ports(const UHDM::module_inst* uhdm_module);
    std::string interface_config_signature(const UHDM::module_inst* uhdm_module);
    std::string iface_cfg_suffix(const UHDM::module_inst* uhdm_module);
    const UHDM::interface_inst* chase_iface_port_copy(const UHDM::interface_inst* ai);
    const UHDM::interface_inst* find_parent_iface_actual(const UHDM::module_inst* child, const UHDM::any* high_conn);
    // Per (value-parameter signature): the interface configurations seen so
    // far.  The first keeps the plain module name, variant k is `...$ifcfg<k>`.
    std::map<std::string, std::vector<std::string>> iface_cfg_variants_;
    std::map<const UHDM::module_inst*, std::string> iface_cfg_suffix_;
    std::string build_interface_module_name(const std::string& base_name,
                                          const std::string& param_signature,
                                          const UHDM::module_inst* uhdm_module);
    // A module instantiated with a `parameter type` keeps the same DefName as
    // its generic definition, but its elaborated ports differ (e.g. a struct
    // port vs the default `logic`).  Returns a signature (empty if the instance
    // has no type parameters) derived from the instance's resolved port widths,
    // so each distinct type binding imports a separately-named module — like
    // Surelog's `$paramod` for value parameters.
    std::string type_param_signature(const UHDM::module_inst* uhdm_module);
    void create_interface_module_with_width(const std::string& interface_name, int width);
    void expand_interfaces();
    bool module_drives(RTLIL::Module* mod, RTLIL::Wire* w);
    bool parent_drives_member(RTLIL::Module* mod, RTLIL::Wire* member);
    void tie_unassigned_two_state_to_zero(const UHDM::module_inst* uhdm_module);
    void finalize_two_state_ties();
    std::vector<std::pair<RTLIL::IdString, RTLIL::IdString>> two_state_tie_candidates_;
    void note_vhdl_net_initial_values(const UHDM::module_inst* uhdm_module);
    std::vector<std::tuple<RTLIL::IdString, RTLIL::IdString, RTLIL::Const>> vhdl_init_tie_candidates_;
    std::vector<std::tuple<RTLIL::IdString, RTLIL::IdString, RTLIL::Const>> vhdl_init_attr_candidates_;
    // Elements (bits of a vector) the initial-block interpreter wrote, per name.
    std::map<std::string, std::set<int64_t>> interp_written_elems_;
    // An interpreter read of a name that is not one of the block's variables
    // is a MODULE signal: its declaration initializer (`reg pass = 1'b1`,
    // the `\init` set before the block runs) or, for a net, its constant
    // driver (`assign val[i] = i` in a generate loop), evaluated with a
    // ConstEval over the netlist built so far.  Both used to read 0: br_gh567
    // compared every `val[j]` against 0 and set `failed`, pr1990029 read its
    // `pass = 1` flag as 0.
    std::unique_ptr<ConstEval> interp_ce_;
    // The `sync always` constant driver import_continuous_assign gives a
    // variable's declaration initializer (`reg x = v;` with no other driver).
    // An interpreted initial block that writes x supersedes the initializer,
    // so it rewrites this driver to the block's final value.
    std::map<RTLIL::Wire*, RTLIL::SyncRule*> decl_init_sta_;
    bool interp_module_value(const std::string& name, int64_t index, int64_t& out);
    void import_symbolic_loop_comb(const UHDM::any* cond_expr, const UHDM::any* body,
        const UHDM::any* step, RTLIL::CaseRule* case_rule, const UHDM::any* src, int bound);
    void collapse_composite_async_condition(RTLIL::Process* proc,
        const std::vector<std::pair<RTLIL::SigSpec, bool>>& triggers);
    // Parameter values of the functions being inlined, innermost last:
    // name -> value, from the function's own param_assigns.
    std::vector<std::map<std::string, RTLIL::SigSpec>> func_param_binds_;
    // The functions whose param_assigns are being evaluated right now: a
    // value that calls back into one of them (IEEE float_pkg, whose bodies
    // Surelog binds) would recurse until the stack overflows.
    std::set<const UHDM::task_func*> func_param_binding_;
    struct FuncParamBind {
        UhdmImporter* imp; bool pushed = false;
        FuncParamBind(UhdmImporter* i, const UHDM::task_func* f);
        ~FuncParamBind() { if (pushed) imp->func_param_binds_.pop_back(); }
    };
    // Tagged unions and pattern matching (LRM 7.3.2, 12.6) -- tagged.cpp.
    struct TaggedLayout {
        int tag_bits = 0;
        int body = 0;                       // widest member
        std::vector<std::pair<std::string, const UHDM::typespec*>> members;
        std::vector<int> widths;
        int width() const { return tag_bits + body; }
        int index(const std::string& n) const {
            for (size_t i = 0; i < members.size(); i++)
                if (members[i].first == n) return (int)i;
            return -1;
        }
    };
    bool tagged_union_layout(const UHDM::typespec* ts, TaggedLayout& out);
    const UHDM::typespec* match_typespec_of(const UHDM::any* e);
    const UHDM::typespec* tagged_union_with_member(const std::string& member);
    RTLIL::SigSpec import_tagged_value(const UHDM::any* tp, const UHDM::typespec* ts);
    RTLIL::SigSpec import_pattern_match(const UHDM::any* pattern, RTLIL::SigSpec value,
        const UHDM::typespec* ts, int case_type);
    RTLIL::SigSpec import_match_operation(const UHDM::operation* op);
    void desugar_case_matches();
    // One scan, shared, by per-type Serializer::ForEachObject: never
    // AllObjects(), which builds a std::map over every object of the
    // ELABORATED design (millions on OpenTitan top_earlgrey, ~2 GB).
    void scan_tagged_objects();
    bool tagged_objects_scanned_ = false;
    std::vector<const UHDM::union_typespec*> tagged_unions_;
    std::vector<UHDM::tagged_pattern*> tagged_patterns_;
    std::vector<UHDM::case_stmt*> case_stmts_;
    // Pattern variables bound by the most recent match, per module.
    std::map<std::string, RTLIL::SigSpec> pattern_var_binds_;
    RTLIL::Module* pattern_var_binds_module_ = nullptr;
    // casez / casex matches: the case type of a desugared match operation.
    std::map<const UHDM::any*, int> match_case_type_;
    dict<RTLIL::Module*, std::pair<bool, pool<RTLIL::Wire*>>> driven_wires_cache_;
    void import_generate_scopes(const UHDM::module_inst* uhdm_module);
    void import_gen_scope(const UHDM::gen_scope* uhdm_scope);
    
    // Primitive gate support
    const UHDM::module_inst* primitives_source(const UHDM::module_inst* uhdm_module);
    bool prims_from_unelab_def_ = false;
    // Pull primitives of the module being imported (net, pull value),
    // resolved against its three-state gates by resolve_pulls().
    std::vector<std::pair<RTLIL::SigSpec, RTLIL::State>> pending_pulls_;
    void resolve_pulls();
    void import_udp(const UHDM::udp* inst);
    void import_primitives(const UHDM::module_inst* uhdm_module);
    void import_primitive_arrays(const UHDM::module_inst* uhdm_module);
    void import_gate(const UHDM::gate* uhdm_gate, const std::string& instance_name = "");
    void import_gate_array(const UHDM::gate_array* uhdm_gate_array);
    void import_gate_array_element(const UHDM::gate* gate_template, const std::string& instance_name, int bit_index);
    
    // Signal and wire management
    RTLIL::SigBit get_sig_bit(const UHDM::any* uhdm_obj);
    RTLIL::SigSpec get_sig_spec(const UHDM::any* uhdm_obj, int width = 1);
    RTLIL::Wire* get_wire(const UHDM::any* uhdm_obj, int width = 1);
    RTLIL::Wire* create_wire(const std::string& name, int width = 1, bool upto = false, int start_offset = 0);
    
    // Helper function to find wire in hierarchical generate scopes
    RTLIL::Wire* find_wire_in_scope(const std::string& signal_name, const std::string& context_for_log = "");
    
    // Expression handling
    RTLIL::SigSpec import_expression(const UHDM::expr* uhdm_expr, const std::map<std::string, RTLIL::SigSpec>* input_mapping = nullptr);
    
    RTLIL::SigSpec import_constant(const UHDM::constant* uhdm_const);
    // LRM (IEEE 1800 Table 11-21) self-determined bit-length of an expression.
    // Returns 0 when the width can't be determined structurally (caller should
    // then leave the imported width unchanged).  Used to size self-determined
    // contexts such as a part-select index, where arithmetic uses max(L,R)
    // (NOT the full-precision sum the assignment-context importer falls back
    // to).
    int self_determined_width(const UHDM::any* node,
        const std::map<std::string, RTLIL::SigSpec>* input_mapping = nullptr);
    RTLIL::SigSpec import_operation(const UHDM::operation* uhdm_op, const UHDM::scope* inst = nullptr, const std::map<std::string, RTLIL::SigSpec>* input_mapping = nullptr);
    RTLIL::SigSpec import_ref_obj(const UHDM::ref_obj* uhdm_ref, const UHDM::scope* inst = nullptr, const std::map<std::string, RTLIL::SigSpec>* input_mapping = nullptr);
    
    // Helper for evaluating expressions with variable substitution (for loop unrolling)
    RTLIL::SigSpec evaluate_expression_with_vars(const UHDM::expr* expr, 
                                                 const std::map<std::string, uint64_t>& vars,
                                                 const std::string& loop_var_name,
                                                 int64_t loop_index);
    
    // Statement interpreter for initial blocks
    void interpret_statement(const UHDM::any* stmt, std::map<std::string, int64_t>& variables,
                            std::map<std::string, std::vector<int64_t>>& arrays,
                            bool& break_flag, bool& continue_flag);
    
    // Expression evaluator for interpreter
    int64_t evaluate_expression(const UHDM::any* expr, std::map<std::string, int64_t>& variables,
                               std::map<std::string, std::vector<int64_t>>& arrays);
    
    // Statement handling
    void import_statement(const UHDM::any* uhdm_stmt, RTLIL::Process* proc = nullptr);
    void import_assignment(const UHDM::assignment* uhdm_assign, RTLIL::Process* proc);
    void import_if_stmt(const UHDM::if_stmt* uhdm_if, RTLIL::Process* proc);
    void import_case_stmt(const UHDM::case_stmt* uhdm_case, RTLIL::Process* proc);
    void import_for_stmt(const UHDM::for_stmt* uhdm_for, RTLIL::Process* proc);
    void import_while_stmt(const UHDM::while_stmt* uhdm_while, RTLIL::Process* proc);
    void import_if_else_comb(const UHDM::if_else* uhdm_if_else, RTLIL::Process* proc);
    void record_ff_blocking_write(const RTLIL::SigSpec& lhs, const RTLIL::SigSpec& rhs);
    void thread_comb_if(RTLIL::SigSpec cond, RTLIL::CaseRule* then_case, RTLIL::CaseRule* else_case,
                        const std::map<std::string, RTLIL::SigSpec>* pre_ccv = nullptr,
                        const std::map<std::string, RTLIL::SigSpec>* then_ccv = nullptr,
                        const std::map<std::string, RTLIL::SigSpec>* else_ccv = nullptr);
    void thread_comb_case(const RTLIL::SigSpec& case_sig, RTLIL::SwitchRule* sw,
                          const std::map<std::string, RTLIL::SigSpec>& pre_ccv,
                          const std::vector<std::map<std::string, RTLIL::SigSpec>>& arm_ccv);
    bool emit_initial_meminit_writes(const UHDM::any* stmt);
    bool emit_initial_readmem(const UHDM::any* stmt);

    // Loop variable substitution helpers
    // Emit the memory writes the sync for-loop unroller collected as
    // $memwr actions.  Shared by every loop-body shape.
    void emit_pending_memory_writes(RTLIL::SyncRule* sync);
    void import_statement_with_loop_vars(const UHDM::any* uhdm_stmt, RTLIL::SyncRule* sync, bool is_reset,
                                         std::map<std::string, int64_t>& var_substitutions);
    RTLIL::SigSpec import_operation_with_substitution(const UHDM::operation* uhdm_op,
                                                      const std::map<std::string, int64_t>& var_substitutions);
    RTLIL::SigSpec import_indexed_part_select_with_substitution(const UHDM::indexed_part_select* ips,
                                                                const std::map<std::string, int64_t>& var_substitutions);
    
    // static_only: promote only STATIC locals (not `automatic` ones).
    void create_block_local_wires(const UHDM::any* stmt, bool static_only = false);
    RTLIL::Memory* static_local_array_memory(const UHDM::any* v);
    bool split_const_addend(const UHDM::expr* e, const UHDM::expr*& core, long long& c);
    bool variable_window(const UHDM::expr* le, const UHDM::expr* re, const UHDM::expr*& lo_core, long long& lo_c,
                         long long& width);
    void rewrite_vhdl_variable_slice_writes(const UHDM::any* stmt, UHDM::Serializer* ser);
    bool same_uhdm_expr(const UHDM::any* a, const UHDM::any* b);
    bool is_block_local_memory(const std::string& var_name);
    void rename_memory(RTLIL::IdString from, RTLIL::IdString to);
    // Static block-local memory -> the block_local_epoch (process) that made it.
    std::map<std::pair<const RTLIL::Module*, std::string>, int> static_local_mem_epoch_;
    // The process body whose static locals import_always_ff promoted first.
    const UHDM::any* early_promoted_stmt_ = nullptr;
    const UHDM::any* early_body_ = nullptr;   // the body read_before_write() scans
    const UHDM::any* vhdl_split_full_body_ = nullptr;  // a split VHDL process's whole block (#2027)
    // The block-local promotion scope shared by the halves of a split VHDL
    // process (0: none): its array variables are ONE memory (#2027).
    int vhdl_split_epoch_ = 0;
    void next_block_local_epoch() {
        if (vhdl_split_epoch_) block_local_epoch = vhdl_split_epoch_;
        else block_local_epoch++;
    }

    // Process-specific import functions
    void import_always_ff(const UHDM::process_stmt* uhdm_process, RTLIL::Process* yosys_proc);
    // SSA cv-threading path for "simple" always_ff bodies (full-wire scalar
    // blocking/non-blocking assignments + if/if-else only, no gen scope).  Gets
    // interleaved blocking/non-blocking ordering and NB snapshots right where
    // the flat $0\-wire+switch model can't (always03).
    bool ff_body_is_simple(const UHDM::any* stmt);
    bool ff_body_has_blocking(const UHDM::any* stmt);
    // Names an always_ff body assigns to themselves (`c <= c`), cached per body.
    std::map<const UHDM::any*, std::set<std::string>> ff_self_hold_cache_;
    const std::set<std::string>& ff_self_hold_names(const UHDM::any* body);
    // Registers an always_ff assigns to themselves (`c <= c`): keep their flop.
    pool<RTLIL::Wire*> explicit_self_hold_regs_;
    void ff_simple_eval(const UHDM::any* stmt,
                        std::map<std::string, RTLIL::SigSpec>& blk,
                        std::map<std::string, RTLIL::SigSpec>& nb);
    RTLIL::SigSpec ff_simple_val(const std::map<std::string, RTLIL::SigSpec>& m,
                                 const std::string& name);
    void import_always_comb(const UHDM::process_stmt* uhdm_process, RTLIL::Process* yosys_proc);
    void import_always(const UHDM::process_stmt* uhdm_process, RTLIL::Process* yosys_proc);
    void import_initial(const UHDM::process_stmt* uhdm_process, RTLIL::Process* yosys_proc);
    bool import_initial_assoc_eval(const UHDM::process_stmt* uhdm_process);
    void import_initial_sync(const UHDM::process_stmt* uhdm_process, RTLIL::Process* yosys_proc);
    void import_initial_comb(const UHDM::process_stmt* uhdm_process, RTLIL::Process* yosys_proc);
    void import_initial_interpreted(const UHDM::process_stmt* uhdm_process, RTLIL::Process* yosys_proc);
    
    // TARGETED FIX: Memory for-loop processing
    bool is_memory_array(const UHDM::net* uhdm_net);
    bool is_memory_array(const UHDM::array_net* uhdm_array);
    bool is_memory_array(const UHDM::array_var* uhdm_array);
    bool has_only_constant_array_accesses(const std::string& array_name);
    bool async_reset_arm_writes_array(const UHDM::any* proc_stmt, const std::string& array_name);
    void process_reset_block_for_memory(const UHDM::any* reset_stmt, RTLIL::CaseRule* reset_case);
    
    // Statement import for different contexts
    void import_statement_sync(const UHDM::any* uhdm_stmt, RTLIL::SyncRule* sync, bool is_reset);
    // Resolve a `foreach (arr[var])` loop to its unroll bounds: the loop
    // variable name and the iterated dimension's [low, low+count) index range.
    // Handles only a SINGLE loop var (multi-dim `arr[i][j]` returns false so
    // the caller falls through).  Returns false when the array dimension is not
    // a constant-foldable range.
    bool foreach_loop_bounds(const UHDM::foreach_stmt* fe, std::string& var,
                             int& low, int& count);
    // One unroll dimension of a `foreach (arr[i, j, k])`: loop var k runs
    // over `count` values from `low` (a skipped slot, `arr[i, , k]`, has no
    // entry).  Unpacked dimensions come first, in declaration order, then the
    // element's packed ones -- the LRM's foreach order (12.7.3).
    struct ForeachDim { std::string var; int low; int count; };
    bool foreach_loop_dims(const UHDM::foreach_stmt* fe, std::vector<ForeachDim>& dims);
    // Run `body` once per iteration of the (possibly multi-dimensional)
    // foreach with every loop var published in loop_values, or warn
    // "Cannot unroll foreach in <ctx> context" when a bound is not constant.
    void unroll_foreach(const UHDM::foreach_stmt* fe, const std::function<void()>& body,
                        const char* ctx);
    // `x++` / `++x` / `x--` / `--x` as a statement, rewritten as the blocking
    // assignment `x = x +/- 1` (cached per operation) so it takes the ordinary
    // assignment path; nullptr if `op` is not such a statement.
    const UHDM::assignment* incdec_stmt_as_assignment(const UHDM::operation* op);
    std::map<const UHDM::operation*, const UHDM::assignment*> incdec_assign_cache_;
    void import_statement_comb(const UHDM::any* uhdm_stmt, RTLIL::Process* proc);
    void import_statement_comb(const UHDM::any* uhdm_stmt, RTLIL::CaseRule* case_rule);
    void import_begin_block_sync(const UHDM::scope* uhdm_begin, RTLIL::SyncRule* sync, bool is_reset);
    void import_begin_block_comb(const UHDM::scope* uhdm_begin, RTLIL::Process* proc);
    void import_assignment_sync(const UHDM::assignment* uhdm_assign, RTLIL::SyncRule* sync);
    void import_assignment_comb(const UHDM::assignment* uhdm_assign, RTLIL::Process* proc);
    void import_assignment_comb(const UHDM::assignment* uhdm_assign, RTLIL::CaseRule* case_rule);
    bool emit_dynamic_expanded_elem_write_sync(const assignment* uhdm_assign);
    // `vec[dyn] <= bit` on a PACKED vector under the always_ff loop path:
    // per-BIT conditional writes keyed into pending_sync_assignments, so
    // repeated writes accumulate through pending_inflight().
    bool emit_dynamic_packed_bit_write_sync(const assignment* uhdm_assign);
    void packed_elem_geometry(const UHDM::bit_select* bs, RTLIL::Wire* w, int& elem_w, int& arr_low);
    // `arr[idx].field <= rhs` with a DYNAMIC index on an EXPANDED array of
    // packed structs, under the always_ff loop path (RSD StoreQueue).
    bool emit_dynamic_expanded_elem_field_write_sync(const assignment* uhdm_assign);
    // A bare net / variable actual the module cannot name (the elaborated view
    // of `port.clk` handed to an instance: a logic_net named `clk`), resolved
    // through its DECLARATION location -- the interface definition that owns
    // the net -- to `<the module's unique port of that interface>.<member>`.
    // Empty when no unique port exists.  Shared by the interface-instance
    // and module-instance port paths.
    RTLIL::SigSpec resolve_bare_iface_member_actual(const UHDM::any* hc,
                                                   const UHDM::module_inst* source,
                                                   const std::string& what);
    bool emit_dynamic_indexed_part_select_write(
        const UHDM::indexed_part_select* ips,
        const UHDM::any* rhs_any,
        RTLIL::Process* proc,
        RTLIL::CaseRule* case_rule,
        RTLIL::SigSpec* out_new_val = nullptr,
        RTLIL::Wire** out_base = nullptr);
    bool emit_dynamic_struct_field_bit_write(
        const UHDM::hier_path* hp,
        const UHDM::any* rhs_any,
        RTLIL::Process* proc,
        RTLIL::CaseRule* case_rule);
    // `iface_port.member[idx] = rhs` where `member` is a packed ARRAY of
    // elements (tnoc's `tnoc_flit [FLITS-1:0] flit`): the element slice of
    // the port's member wire, by the member's declared geometry.
    // The declaration (variable / net) of member `mem` of the interface an
    // interface PORT `base` (placeholder wire with interface_type) is typed by.
    const UHDM::any* iface_port_member_decl(const std::string& base, const std::string& mem);
    // A bare NAMED logic_typespec (no ranges, no element type) that is a
    // typedef taken through one of this module's interface ports, resolved
    // to the interface's own typedef of that name; any other typespec is
    // returned unchanged.
    const UHDM::typespec* resolve_iface_port_typedef(const UHDM::typespec* ts);
    std::map<std::string, const UHDM::typespec*> iface_port_typedef_cache_;
    // Set by the compile-time evaluator when a reference resolved to
    // something that is not a constant (a module / interface signal):
    // the fold is then discarded and the call inlined instead.
    bool const_eval_hit_signal_ = false;
    // The interface instance named `name` ("u_sel", "flit_if[2]") in the
    // current module or any of its generate scopes (interface arrays' elements
    // included), preferring one on the current generate-scope path.
    const UHDM::instance* find_iface_instance_by_name(const std::string& name);
    bool emit_iface_member_elem_write(const UHDM::hier_path* hp,
                                      const UHDM::any* rhs_any,
                                      RTLIL::Process* proc,
                                      RTLIL::CaseRule* case_rule);
    // `arr[idx].field = rhs` (dynamic element index) on an unpacked struct
    // array represented as a flat wire — full-width mask/shift/or RMW.
    bool emit_dynamic_array_elem_field_write(
        const UHDM::hier_path* hp,
        const UHDM::any* rhs_any,
        RTLIL::Process* proc,
        RTLIL::CaseRule* case_rule,
        const UHDM::assignment* asg = nullptr);
    // Constant-index bit-slice of a PACKED multi-dim var_select (`box[x][y][z]`
    // inside a function body).  Mirrors the read path's packed-flatten formula
    // (dims outer->inner, stride in bits, MSB-first).  `ctx` resolves the index
    // and typespec-range expressions (loop-unrolled constants + function
    // localparams).  Returns true and sets off/width for the fully/partially-
    // indexed CONSTANT case (used by the function inliner's var_select LHS).
    // `total_width` (the staged base's width) lets an UNPACKED function-local
    // array -- no Actual_group, dims on the declaration -- be sliced too.
    bool varselect_const_bitslice(
        const UHDM::var_select* vs,
        std::map<std::string, RTLIL::SigSpec>* ctx,
        int& off, int& width, int total_width = 0);
    // Outer-dimension geometry of a SINGLE-index bit_select `base[i]` on a packed
    // multi-dim local/param (`plane_t c; c[x]` = `logic [4:0][W-1:0]`, box_t):
    // the selected element is the whole first-dim slice = total_width/outer_size
    // bits, at (i-outer_lo)*elem_w.  The dims may live on the var's own Ranges()
    // OR, for a TYPEDEF'd type, on its typespec's logic_typespec Ranges().
    // Returns false if the outer dim isn't a resolvable constant range.
    RTLIL::Const vpi_value_to_const(const std::string& val_str, int width);
    // `packed_dim` (optional) reports whether the outer dimension is a PACKED
    // one (typespec / net / var ranges) or an UNPACKED one (io_decl, array_var,
    // array_net, array_typespec ranges).  Only a packed ascending range puts
    // index `lo` at the TOP; an unpacked array keeps element `lo` at the low
    // offset of its flattened vector.
    bool bitselect_outer_dim(const UHDM::any* ag, int total_width,
                             int& elem_w, int& outer_lo, int* outer_hi = nullptr,
                             bool* packed_dim = nullptr);
    const UHDM::any* find_enclosing_tf_decl(const UHDM::any* node, const std::string& name);

    // Set by import_hier_path's interface-member-select branch around the
    // bit/part-select it delegates: the base wire for THIS name is already
    // resolved (`\<ifport>.<member>`) and must not be looked up by name
    // again.  A member whose name collides with a module-level local
    // (VeeR EL2 el2_lsu_dccm_mem declares `dccm_bank_dout` AND reads
    // `dccm_mem_export.dccm_bank_dout[i]`) otherwise resolved to the local,
    // turning the statement into a self-assignment.
    std::string iface_sel_base_name_;
    bool tf_local_lhs(const UHDM::any* lhs_expr, RTLIL::SigSpec& lhs_out);
    // Loop variables whose comb for-loop is CURRENTLY being unrolled, outermost
    // first.  Distinguishes an enclosing loop's variable (restore its value
    // after a nested loop over the same name) from a SIBLING loop's leftover
    // `loop_values` entry (publish the post-loop value instead) -- see the
    // comment at the `fl_had_outer` computation in process.cpp.
    std::vector<std::string> unrolling_loop_vars_;
    // Names of the `foreach` index variables whose loops are mid-unroll.  The
    // LRM (12.7.3) types them `int`, i.e. SIGNED; Surelog gives them the
    // iterated array's element typespec instead, so is_expr_signed() consults
    // this set before the UHDM object.
    std::set<std::string> foreach_loop_vars_;

    void record_concat_tf_local_inflight(const RTLIL::SigSpec& lhs,
                                         const RTLIL::SigSpec& rhs);
    RTLIL::SigSpec mapped_inflight(const RTLIL::SigSpec& mapped);
    // Dynamic element / bit(-range) writes into a PACKED array (flat wire):
    // `mem_n[wptr] = data`, `wr_be[0][idx] = '1`, `wr_be[0][idx+:W] = '1`.
    // The value a process has assigned to `tgt` SO FAR: the actions and
    // switches already emitted into `root`, folded in order into a mux chain
    // (first matching case of a switch wins, as `proc` lowers it).  Used as
    // the read-modify-write base of a DYNAMIC packed write inside an
    // always_ff body, where current_comb_values is empty by design.
    RTLIL::SigSpec case_inflight_value(RTLIL::CaseRule* root,
                                       const RTLIL::SigSpec& tgt,
                                       const RTLIL::SigSpec* base = nullptr);
    bool emit_dynamic_unpacked_2d_flat_write(const UHDM::any* lhs_e, const UHDM::any* rhs_any,
                                             RTLIL::Process* proc, RTLIL::CaseRule* case_rule);
    bool emit_dynamic_packed_select_write(
        const UHDM::any* lhs_e,
        const UHDM::any* rhs_any,
        RTLIL::Process* proc,
        RTLIL::CaseRule* case_rule);
    bool emit_dynamic_concat_lhs_write(const UHDM::assignment* assign,
        RTLIL::Process* proc, RTLIL::CaseRule* case_rule);
    // When set, emit_dynamic_packed_select_write and
    // emit_dynamic_array_elem_field_write write this value instead of
    // importing their RHS expression (concat-LHS operand slices; a task
    // output copied back into `arr[idx].field`).
    const RTLIL::SigSpec* dyn_write_rhs_override = nullptr;
    bool emit_dynamic_unpacked_array_write(
        const UHDM::bit_select* bs,
        const UHDM::any* rhs_any,
        RTLIL::Process* proc,
        RTLIL::CaseRule* case_rule);
    // Shared implementation.  slice_off >= 0 writes only [slice_off +: slice_w]
    // of the selected element (`mem[addr][i*8 +: 8] <= ...`).
    // True when the enclosing process is level-sensitive (STa sync only).
    bool level_sensitive_comb_process() const;
    // Staging temp for a per-element array write inside a level-sensitive
    // process; nullptr when there is nothing to stage into.
    RTLIL::Wire* stage_level_sensitive_elem(RTLIL::Wire* ew,
                                            const std::string& ename);
    RTLIL::SigSpec memwr_size_addr(RTLIL::SigSpec& addr, int aw);
    bool emit_dynamic_unpacked_array_elem_write(
        const std::string& base_name,
        const UHDM::any* idx_expr,
        const UHDM::any* rhs_any,
        int slice_off,
        int slice_w,
        RTLIL::Process* proc,
        RTLIL::CaseRule* case_rule);
    // `arr[dyn][const +: W] <= rhs` on an expanded unpacked array: recognises
    // the var_select shape and routes it to the emitter above.
    bool emit_dynamic_tail_as_ifs(const UHDM::var_select* vs, const UHDM::any* rhs_any,
                                  RTLIL::Process* proc, RTLIL::CaseRule* case_rule);
    bool emit_dynamic_unpacked_array_partial_write(
        const UHDM::any* lhs,
        const UHDM::any* rhs_any,
        RTLIL::Process* proc,
        RTLIL::CaseRule* case_rule);
    RTLIL::SigSpec create_compound_op_cell(int vpi_op_type, RTLIL::SigSpec lhs_val, RTLIL::SigSpec rhs_val, const UHDM::assignment* uhdm_assign);
    void import_if_stmt_sync(const UHDM::if_stmt* uhdm_if, RTLIL::SyncRule* sync, bool is_reset);
    void import_if_stmt_comb(const UHDM::if_stmt* uhdm_if, RTLIL::Process* proc);
    void import_case_stmt_sync(const UHDM::case_stmt* uhdm_case, RTLIL::SyncRule* sync, bool is_reset);
    void import_case_stmt_comb(const UHDM::case_stmt* uhdm_case, RTLIL::Process* proc);
    bool apply_case_qualifier_attrs(const UHDM::case_stmt* uhdm_case, RTLIL::SwitchRule* sw);
    void emit_full_case_default(const UHDM::case_stmt* uhdm_case, RTLIL::SwitchRule* sw);

    // Task inlining for combinational processes
    void import_task_call_comb(const UHDM::task_call* tc, RTLIL::Process* proc);
    // Shared task/function-as-statement inliner — called from
    // `import_task_call_comb` and from the `vpiFuncCall` dispatch in
    // `import_statement_comb` (a `void function` used procedurally).
    // The task / void-function body mapping in force while a body statement
    // (`for`, `if`, `case`) is delegated to the generic comb dispatchers:
    // a nested call statement met there must resolve its actuals against
    // it (RSD Decoder's `EmitInvalidOp(microOps[i])` inside the decode
    // functions' loops), not against the module's same-named wires.
    const std::map<std::string, RTLIL::SigSpec>* bridged_task_mapping_ = nullptr;
    // `target_case`: the case rule the call statement sits in (an arm of a
    // comb `case` / `if`), where the output write-backs must land so the
    // call stays conditional; nullptr = the process root.
    void import_tf_call_comb(const UHDM::tf_call* tc,
                             const UHDM::task_func* task_def,
                             RTLIL::Process* proc,
                             const std::map<std::string, RTLIL::SigSpec>* outer_mapping = nullptr,
                             RTLIL::CaseRule* target_case = nullptr);
    void inline_task_body_comb(const UHDM::any* stmt, RTLIL::Process* proc,
                               std::map<std::string, RTLIL::SigSpec>& task_mapping,
                               const std::string& context, const std::string& block_prefix,
                               const UHDM::any* process_src);
    // Method-function call on an interface object inlined into the
    // enclosing combinational always block.  The function body's
    // assignments to interface signals become assignments to the
    // calling module's `\prefix.signal` wires.
    void import_method_func_call_comb(const UHDM::method_func_call* tc,
                                      RTLIL::Process* proc);

    // Function inlining for combinational processes
    RTLIL::SigSpec import_func_call_comb(const UHDM::func_call* fc, RTLIL::Process* proc);
    void inline_func_body_comb(const UHDM::any* stmt, RTLIL::Process* proc,
                               std::map<std::string, RTLIL::SigSpec>& func_mapping,
                               const std::string& func_name,
                               const std::string& context, const std::string& block_prefix,
                               const UHDM::any* process_src);

    // Assertion handling
    void import_immediate_assert(const UHDM::immediate_assert* assert_stmt, RTLIL::Wire*& enable_wire);
    void import_immediate_cover(const UHDM::immediate_cover* cover_stmt, RTLIL::Wire*& enable_wire);
    void import_immediate_assume(const UHDM::immediate_assume* assume_stmt, RTLIL::Wire*& enable_wire);

    // System task handling ($display, $write, etc.)
    // Creates a $print cell; EN default=0 added to proc_root_case, EN=1 added to active_case.
    // If active_case == proc_root_case, it is an unconditional display.
    void import_display_stmt(const UHDM::sys_func_call* call,
                             RTLIL::CaseRule* proc_root_case,
                             RTLIL::CaseRule* active_case);
    
    // Additional expression types
    RTLIL::SigSpec import_part_select(const UHDM::part_select* uhdm_part, const UHDM::scope* inst = nullptr, const std::map<std::string, RTLIL::SigSpec>* input_mapping = nullptr);
    void apply_block_local_range(RTLIL::Wire* w, const UHDM::any* var);
    bool attribute_prefix_range(const UHDM::any* prefix, int& left, int& right);
    // The index range an UNCONSTRAINED formal (`v : std_logic_vector`) takes
    // from its actual for the call being inlined (VHDL: the formal's bounds
    // are the actual's), keyed by its io_decl.  Read by attribute_prefix_range
    // so `v'range` / `v'left` inside the body fold.
    std::map<const UHDM::any*, std::pair<int, int>> unconstrained_formal_range_;
    // While a VHDL protected-type method is inlined: the protected body's
    // variables, aliased in name_map to the object's `t.<member>` state; the
    // function inliner seeds every one with its in-flight value (#2044).
    std::vector<std::string> vhdl_method_seed_members_;
    RTLIL::SigSpec import_vhdl_protected_method_call(const UHDM::method_func_call* mc, const std::string& obj,
                                                     const std::map<std::string, RTLIL::SigSpec>* input_mapping);
    RTLIL::SigSpec continue_condition_bit(const UHDM::any* stmt);
    // The width of a VHDL function's UNCONSTRAINED vector result (`return
    // std_logic_vector`), from its actuals: the widest actual passed to an
    // unconstrained vector formal (#2013).  -1 when the return is
    // constrained, or no such formal exists.
    int vhdl_unconstrained_return_width(const UHDM::function* f, const std::vector<RTLIL::SigSpec>& args);
    RTLIL::SigSpec import_attribute_name(const UHDM::attribute_name* an);
    void vhdl_string_select_geometry(const UHDM::any* ag, int total, int& elem_w, int& outer_lo,
                                     int& outer_hi, bool& packed_dim);
    RTLIL::SigSpec import_bit_select(const UHDM::bit_select* uhdm_bit, const UHDM::scope* inst = nullptr, const std::map<std::string, RTLIL::SigSpec>* input_mapping = nullptr);
    RTLIL::SigSpec import_bit_select_inner(const UHDM::bit_select* uhdm_bit, const UHDM::scope* inst, const std::map<std::string, RTLIL::SigSpec>* input_mapping);
    RTLIL::SigSpec import_indexed_part_select(const UHDM::indexed_part_select* uhdm_indexed, const UHDM::scope* inst = nullptr, const std::map<std::string, RTLIL::SigSpec>* input_mapping = nullptr);
    /// The DECLARED bounds of a 1-D vector, looked up BY NAME in the current
    /// instance.  An indexed part-select carries no vpiActual (its vpiParent is
    /// the enclosing var_select, not a ref_obj), so unlike bit_select it cannot
    /// reach the typespec from the node -- and `logic [3:2] q` needs it, because
    /// the RTLIL wire starts at bit 0 and `q[2 +: 2]` means bits [1:0].
    /// Returns false when the name has no single-range logic typespec.
    bool declared_vector_bounds(const UHDM::any* node, const std::string& name,
                                int& left, int& right);
    /// Memo for declared_vector_bounds: (instance, name) -> bounds, with
    /// {INT_MIN, INT_MIN} recording "no single-range declaration".
    std::map<std::pair<const UHDM::module_inst*, std::string>, std::pair<int, int>>
        decl_vec_bounds_cache_;
    RTLIL::SigSpec import_concat(const UHDM::operation* uhdm_concat, const UHDM::scope* inst = nullptr);
    // True when `node` sits inside a task / function DEFINITION (an inlined
    // body's statements are its children), false for an always block or
    // module-level statement.  find_enclosing_tf_decl also answers for a
    // begin-block local of an ALWAYS block, which is no task formal.
    static bool within_task_func(const UHDM::any* node) {
        for (const UHDM::any* p = node; p; p = p->VpiParent()) {
            if (dynamic_cast<const UHDM::task_func*>(p)) return true;
            if (dynamic_cast<const UHDM::process_stmt*>(p) ||
                dynamic_cast<const UHDM::instance*>(p))
                return false;
        }
        return false;
    }
    RTLIL::SigSpec import_struct_unpacked_member_select(const UHDM::ref_obj* bref, const UHDM::var_select* vs, const UHDM::scope* inst, const std::map<std::string, RTLIL::SigSpec>* input_mapping);
    RTLIL::Const relayout_function_unpacked_table(const UHDM::any* param_obj, const UHDM::any* rhs, const RTLIL::Const& value, const std::string& param_name);
    static std::vector<RTLIL::Const> case_inside_range_cubes(long long lo, long long hi, int w);
    RTLIL::SigSpec import_enum_builtin_method(const UHDM::any* base_el,
        const std::string& func_name, const UHDM::VectorOfany* call_args,
        const std::map<std::string, RTLIL::SigSpec>* input_mapping);
    RTLIL::SigSpec import_child_param_read(const UHDM::hier_path* hp,
        const std::map<std::string, RTLIL::SigSpec>* input_mapping);
    RTLIL::SigSpec import_xmr_read(const UHDM::hier_path* uhdm_hier);
    const UHDM::module_inst* top_module_named(const std::string& name) const;
    void resolve_upward_refs();
    int xmr_leaf_width(const std::vector<std::string>& names, size_t first);
    RTLIL::SigSpec import_hier_path(const UHDM::hier_path* uhdm_hier, const UHDM::scope* inst = nullptr, const std::map<std::string, RTLIL::SigSpec>* input_mapping = nullptr);
    // `PARAM[idx].field` where PARAM is an unpacked array of structs.  Empty
    // SigSpec when this is not that shape, so callers can fall through.
    RTLIL::SigSpec import_param_array_elem_field(const UHDM::bit_select* bs,
                                                 const std::vector<std::string>& fields,
                                                 const UHDM::scope* inst = nullptr,
                                                 const std::map<std::string, RTLIL::SigSpec>* input_mapping = nullptr,
                                                 const RTLIL::SigSpec* idx_in = nullptr);
    
    // Side-effect helpers for assignment expressions and inc/dec
    void emit_comb_assign(RTLIL::SigSpec lhs, RTLIL::SigSpec rhs, RTLIL::Process* proc);
    bool dyn_new_element_assigns(const UHDM::assignment* a,
                                 std::vector<std::pair<RTLIL::SigSpec, RTLIL::SigSpec>>& out);
    RTLIL::SigSpec map_to_temp_wire(RTLIL::SigSpec sig);
    void fold_whole_array_writes_onto_elements(std::vector<AssignedSignal>& assigned_signals);
    // `\arr[k]` per-element alias wire of a flat unpacked array `\arr` (both
    // wires exist; import_module alias-connects them) -> the flat wire, with
    // `off` = element k's bit offset in it.  nullptr for any other wire.
    RTLIL::Wire* alias_elem_base(RTLIL::Wire* w, int& off);
    // In-flight (current_comb_values) bookkeeping across the flat/element
    // alias: a whole-array write seeds every `arr[k]`; an element write is
    // spliced into `arr`.
    void seed_alias_elems_inflight(RTLIL::Wire* flat, const RTLIL::SigSpec& val);
    // Current (in-flight) value of a compound-assignment target (`x op= rhs`):
    // a select-shaped LHS (`acc[7:0]`, `key[0][7:0]`, `s.f`) is re-imported as
    // a READ through the comb map so the RMW chains on the threaded value.
    RTLIL::SigSpec compound_lhs_current(const UHDM::any* lhs_expr, const RTLIL::SigSpec& lhs);
    RTLIL::SigSpec remap_inflight_read(const RTLIL::SigSpec& res);
    // Element struct typespec of an unpacked array of packed structs (see
    // expression.cpp) — nullptr when the element is not a struct.
    // Typespec of the struct MEMBER a hier_path LHS (`hw2reg.tpm_cap`)
    // addresses: base ref's struct typespec walked by the member path.
    const UHDM::typespec* hier_path_member_typespec(const UHDM::hier_path* hp);
    const UHDM::typespec* assignment_lhs_hier_path_typespec(const UHDM::operation* op);
    const UHDM::typespec* unpacked_array_elem_struct_ts(const std::string& base,
                                                        const UHDM::any* actual,
                                                        const UHDM::scope* inst,
                                                        RTLIL::Wire* elem0);
    void splice_alias_elem_inflight(RTLIL::Wire* elem, int off, const RTLIL::SigSpec& val);

    // Utility functions
    RTLIL::IdString new_id(const std::string& name);
    std::string get_name(const UHDM::any* uhdm_obj);
    int get_width(const UHDM::any* uhdm_obj, const UHDM::scope* inst = nullptr);
    // True iff the actual_typespec is one of the integral typespecs marked signed
    // (logic, bit, int, integer, shortint, longint, byte). Walks no further than
    // the typespec itself; pass an Actual_typespec result.
    bool is_typespec_signed(const UHDM::any* actual_typespec);
    // True iff the expression e is signed for the purposes of SV LRM 12.5.1
    // case-statement context extension. Walks ref_obj into its target (variable,
    // parameter, or net) and inspects VpiSigned() / Typespec.
    bool is_expr_signed(const UHDM::expr* e);
    // `B = A` between whole unpacked arrays declared in OPPOSITE directions: reverse the element chunks (copy by position, LRM 7.6).
    RTLIL::SigSpec reorder_whole_array_copy(const UHDM::any* lhs_e, const UHDM::any* rhs_e, RTLIL::SigSpec rhs);
    // True for a streaming concatenation `{<<{...}}` / `{>>{...}}` (any slice size).
    static bool is_stream_op(const UHDM::any* e);
    // Present unpacked-array ports with element 0 at the MSB (slang/Verilator).
    void reverse_unpacked_array_ports();
    int context_operand_width(const UHDM::any* o, const std::map<std::string, RTLIL::SigSpec>* input_mapping);
    void equality_extend_operands(const UHDM::operation* uhdm_op, RTLIL::SigSpec& lhs, RTLIL::SigSpec& rhs);
    RTLIL::SigSpec case_item_wildcards(const UHDM::case_stmt* uhdm_case, const RTLIL::SigSpec& sig);
    std::set<std::string> dyn_expanded_skipped_;   // filled by extract_assigned_signals
    bool int_atom_param_resize(const UHDM::any* param, const UHDM::any* rhs, RTLIL::Const& value);
    int unsized_literal_width(const RTLIL::Const& digits);
    void fill_default_call_args();
    bool dedup_dyn_bitsel_ = false;   // see import_process / import_bit_select_inner
    std::map<std::string, RTLIL::SigSpec> dyn_bitsel_cache_;
    void check_replication_width(long long count, int width, const UHDM::any* where);
    void drop_constant_target_actions();
    RTLIL::SigSpec import_case_item_expr(const UHDM::case_stmt* cs, const UHDM::expr* e,
            const std::map<std::string, RTLIL::SigSpec>* input_mapping = nullptr);
    bool one_bit_array_is_memory(const std::string& name, int unpacked_dims);
    RTLIL::SigSpec wildcard_eq(const RTLIL::SigSpec& sig, const RTLIL::SigSpec& cmp);
    // SV §11.8.1: a binary arithmetic op (+ - * / %) is SIGNED only if EVERY
    // operand is signed; any unsigned operand makes the whole op unsigned.
    // Uses is_expr_signed on the UHDM operands so constants are classified
    // correctly (the RTLIL SigSpec loses a constant's signedness).
    bool operands_all_signed(const UHDM::operation* op);
    void import_attributes(dict<RTLIL::IdString, RTLIL::Const> &attributes, const UHDM::any* uhdm_obj);
    void import_memory_objects(const UHDM::module_inst* uhdm_module);
    void add_src_attribute(dict<RTLIL::IdString, RTLIL::Const>& attributes, const UHDM::any* uhdm_obj);
    std::string get_src_attribute(const UHDM::any* uhdm_obj);
    static std::string param_value_for_name(const std::string& value);
    RTLIL::IdString get_unique_cell_name(const std::string& base_name);
    UHDM::VectorOfany *begin_block_stmts(const any *stmt);
    // `if (c) { ...; return; } REST` inside an inlined task / void-function body:
    // a synthesized `if (c) {...} else { REST }` (nullptr when no arm returns).
    const UHDM::any* return_guarded_rest(const UHDM::any* if_node, UHDM::VectorOfany* stmts, size_t idx);
    void extract_assigned_signals(const any* stmt, std::vector<AssignedSignal>& signals);
    // Whether an offset/index expression (of an indexed part-select or a
    // bit-select LHS) references a runtime signal or an UNSUBSTITUTED for-loop
    // variable — in which case extract_assigned_signals must NOT import it to
    // test const-ness (importing a bare loop-var ref fabricates an undriven
    // wire + dead cell: the ibex_alu g_alu_rvb `.b`/`.h` residual).  A genvar
    // already in loop_values, or a parameter/constant, is compile-time constant
    // (folds on import), so it returns false.
    bool offset_is_dynamic(const UHDM::any* e);
    // Value of a package parameter reached by its bare name (`import pkg::*`).
    const RTLIL::Const* imported_package_param(const std::string& name);
    // A variable reference with no module wire yet (a loop-declared index):
    // a const-ness probe must not import it (issue #1742).
    bool index_refs_unmaterialised_var(const UHDM::any* e);
    // `unique` / `priority if` with no final else: X the implicit else arm.
    bool fill_unique_if_default(RTLIL::CaseRule* then_case, RTLIL::CaseRule* default_case);
    // For-loop variables of the loops enclosing the statement extract_assigned_signals
    // is scanning (a per-iteration constant once the loop is unrolled).
    std::set<std::string> scan_loop_vars_;
    bool index_is_loop_constant(const UHDM::any* e);
    // Collect the control-variable names of every `for` loop in a statement
    // (e.g. `for (i=...)`) so they can be excluded from a register/reset set —
    // a loop counter is not a flip-flop and has no constant async-reset value.
    void collect_for_loop_var_names(const any* stmt, std::set<std::string>& names);
    // Collect names of signals with at least one LIVE (not statically
    // dead-guarded by a const-false/true `if`) assignment.  A register assigned
    // ONLY in dead branches must not become an (async-reset) FF, and a comb
    // signal assigned only in dead branches must not get a self-hold temp
    // (spurious latch).  With fold_guards=false every branch is treated as
    // live — the two runs' set difference is exactly the dead-guarded names,
    // so LHS shapes this scan can't see (concats, var_selects) land in
    // neither set and are never pruned.
    void collect_live_assigned_signals(const UHDM::any* stmt, bool live,
                                       std::set<std::string>& out,
                                       bool fold_guards = true);
    // Evaluate an `if` condition to a compile-time constant WITHOUT creating
    // cells: 0 (false), 1 (true), or -1 (not a resolvable constant).
    int const_cond_value(const UHDM::any* cond);
    // Lowest declared index of an expanded unpacked array (`\base[k]` element
    // wires) — usually 0, but a `[N:1]` declaration starts at 1.  -1 when no
    // element wire exists (not an expanded array).
    int expanded_array_low(const std::string& base_name);
    // Declared [left:right] of an interface ARRAY: the actual named `name`
    // declared in `scope_inst` (a module_inst or gen_scope, elaborated copy
    // consulted too), or the formal behind a child port's Low_conn.
    bool iface_array_decl_range(const std::string& name, const UHDM::any* scope_inst, int& l, int& r);
    bool iface_port_decl_range(const UHDM::port* p, int& l, int& r);
    // Ordinal k (0-based, from the declared LEFT) of a [l:r] array -> index.
    static int array_ordinal_index(int l, int r, int k) { return l <= r ? l + k : l - k; }
    std::string expanded_array_base(const std::string& name);
    void collect_dynamic_expanded_array_writes(const any* stmt, std::set<std::string>& names, RTLIL::Module* module);
    void extract_lhs_signals(const UHDM::expr* lhs_expr, std::vector<AssignedSignal>& signals);
    void extract_assigned_signal_names(const any* stmt, std::set<std::string>& signal_names);
    // Collect base names of signals written via BLOCKING (`=`) assignments
    // only (combinational temps), skipping non-blocking (`<=`) FF writes.
    void collect_blocking_assigned_names(const any* stmt, std::set<std::string>& signal_names);
    bool contains_complex_constructs(const any* stmt);
    bool is_memory_write(const assignment* assign, RTLIL::Module* module);
    // `mem[addr].field` on a MEMORY of structs / records: the memory's name,
    // the address expression and the field's bit range in the word (#2090).
    bool mem_field_select(const UHDM::any* e, std::string& mem_name,
                          const UHDM::expr*& addr, int& lo, int& w);
    // Parse a partial memory-select LHS/RHS `mem[addr][sel]` (var_select) into
    // the address expression and the constant bit range [lo,hi] of its slice.
    // Handles part_select (`[hi:lo]`) and indexed_part_select (`[base+:w]` /
    // `[base-:w]`).  Returns false if there is no selector or it isn't constant.
    // `mem_word_width` lets the parser fold a MIDDLE index (`mem[addr][j][sel]`,
    // where the word is a packed array) into lo/hi; pass 0 when unknown.
    // `lin_addr` (when given) receives the LINEARIZED address of a memory
    // with two or more unpacked dimensions (`a[i][j]` on `logic [W-1:0]
    // a[R][C]` -> (i-lo0)*C + (j-lo1)); the callers use it instead of
    // importing `addr_expr`.  Empty for a one-dimensional memory.
    bool parse_mem_partial_select(const UHDM::var_select* vs,
                                  const UHDM::expr*& addr_expr, int& lo, int& hi,
                                  int mem_word_width,
                                  RTLIL::SigSpec* lin_addr = nullptr,
                                  const std::map<std::string, RTLIL::SigSpec>* input_mapping = nullptr);
    // Number of unpacked dimensions recorded on a memory (1 when none recorded).
    int mem_unpacked_dims(const RTLIL::Memory* mem);
    // Row-major address of `idx` (one expression per unpacked dimension).
    bool mem_linear_address(RTLIL::Memory* mem, const std::vector<const UHDM::any*>& idx,
                            RTLIL::SigSpec& addr,
                            const std::map<std::string, RTLIL::SigSpec>* input_mapping);
    // Same, from already-imported index values.
    bool mem_linear_address_specs(RTLIL::Memory* mem, const std::vector<RTLIL::SigSpec>& idx,
                                  RTLIL::SigSpec& addr);
    // Stamp the per-dimension geometry of a multi-dimensional unpacked array
    // on its memory (attributes read back by mem_unpacked_dims / mem_linear_address).
    void stamp_mem_unpacked_dims(RTLIL::Memory* mem, const std::vector<int>& sizes,
                                 const std::vector<int>& los);
    void scan_for_memory_writes(const any* stmt, std::set<std::string>& memory_names, RTLIL::Module* module);
    bool has_for_loop(const any* stmt);
    bool needs_sync_path(const any* stmt, bool inside_conditional = false);
    bool expr_only_loop_vars(const any* e, const std::vector<std::string>& lvs);
    std::vector<std::string> nsp_loop_vars_;   // loop variables enclosing needs_sync_path's walk
    const assignment* find_assignment_for_lhs(const any* stmt, const expr* lhs_expr);

    // Helper to extract RTLIL::Const from UHDM Value string
    static RTLIL::Const extract_const_from_value(const std::string& value_str);
    // Fold a CONSTANT real-valued expression (real literals, the real math system
    // functions, +-*/ and casts over them) to a double; false when any leaf is not
    // a constant.  `saw_real` reports whether a real literal or real function was
    // involved (an all-integer tree is left to the integer paths).
    bool try_eval_real(const UHDM::any* e, double& out, bool& saw_real, int depth = 0);
    // Import an expression used as a CONDITION (if / ?: / ! / && / ||): a
    // constant REAL there is true when nonzero, not when its integer
    // conversion is (`localparam real Q = 0.25; if (Q)` is TRUE).
    RTLIL::SigSpec import_condition(const UHDM::any* e, const std::map<std::string, RTLIL::SigSpec>* input_mapping = nullptr);
    static RTLIL::Const import_attribute_value(const UHDM::attribute* attr);
    RTLIL::SigSpec extract_function_return_value(const UHDM::any* stmt, const std::string& func_name, int width);
    
    // Process function body and generate process blocks
    void scan_for_return_variables(const UHDM::any* stmt, const std::string& func_name,
                                   std::set<std::string>& return_vars, const UHDM::function* func_def = nullptr);
    void scan_for_direct_return_assignment(const UHDM::any* stmt, const std::string& func_name, bool& found);
    bool function_body_writes_to(const UHDM::any* stmt, const std::string& var_name);
    // Written `static` locals of an automatic function (LRM 6.21): state kept
    // across calls.  Each is backed by one module register `\<fn>.<var>`.
    std::vector<const UHDM::variables*> function_static_state_vars(const UHDM::function* f);
    // value of a static-state register within the always_ff being imported
    std::map<RTLIL::Wire*, RTLIL::SigSpec> static_state_inflight_;
    // initial block (STi): constant value of each blocking write so far,
    // read by a later NONBLOCKING assignment's RHS (yosys#1400)
    std::map<std::string, RTLIL::SigSpec> init_blocking_consts_;
    std::set<std::string> active_static_vars_;   // while a body with static state is imported
    bool stmt_contains_return(const UHDM::any* s, int depth = 0);
    // A `break` that belongs to the loop whose body `s` is: nested loops own
    // their own breaks and are not descended into.
    bool stmt_contains_break(const UHDM::any* s, int depth = 0);
    // True when `nm` is the loop variable of a `for` enclosing `ref`.
    bool ref_names_an_enclosing_loop_var(const std::string& nm,
                                         const UHDM::any* ref) const;
    // True when `nm` names a TYPE visible from `ref` (package / module-local
    // typedef, type parameter, `$unit`) rather than a signal.
    bool ref_names_a_visible_type(const std::string& nm,
                                  const UHDM::any* ref) const;
    bool stmt_assigns_name(const UHDM::any* s, const std::string& nm, int depth = 0);
    // An assignment to `nm` whose RHS also reads `nm` (an ACCUMULATOR): such a
    // local must NOT be aliased onto the function's result staging wire.
    bool stmt_self_accumulates_name(const UHDM::any* s, const std::string& nm,
                                    int depth = 0);
    // Process `stmt` only while none of the SSA guard values named by
    // `guard_keys` ("$__ret_taken$": the function has returned;
    // "$__brk_taken$": the enclosing unrolled loop has broken) is set.
    void process_stmt_guarded(const UHDM::any* stmt,
        RTLIL::CaseRule* case_rule, RTLIL::Wire* result_wire,
        std::map<std::string, RTLIL::SigSpec>& input_mapping,
        const std::string& func_name, int& temp_counter,
        const std::string& func_call_context,
        const std::map<std::string, int>& local_var_widths,
        const std::vector<std::string>& guard_keys);
    const UHDM::typespec* bitselect_elem_typespec(const UHDM::bit_select* bs);
    UHDM::any* find_param_decl_typespec(std::string_view name, const UHDM::any* scope);
    bool resolve_struct_array_elem_member_lhs(const UHDM::assignment* assign,
        const UHDM::hier_path* hp, std::map<std::string, RTLIL::SigSpec>& mapping,
        std::string& base_name, int& off, int& width);
    void process_stmt_to_case(const UHDM::any* stmt, RTLIL::CaseRule* case_rule,
                              RTLIL::Wire* result_wire,
                              std::map<std::string, RTLIL::SigSpec>& input_mapping,
                              const std::string& func_name,
                              int& temp_counter,
                              const std::string& func_call_context,
                              const std::map<std::string, int>& local_var_widths = {});
    
    RTLIL::Process* generate_function_process(const UHDM::function* func_def, const std::string& func_name,
                                              const std::vector<RTLIL::SigSpec>& args, RTLIL::Wire* result_wire, const UHDM::func_call* fc);
    
    // New context-aware function processing
    RTLIL::SigSpec process_function_with_context(const UHDM::function* func_def,
                                                 const std::vector<RTLIL::SigSpec>& args,
                                                 const UHDM::func_call* call_site,
                                                 FunctionCallContext* parent_ctx = nullptr);
    
    // Helper to create unique instance IDs for function calls
    std::string create_function_instance_id(const std::string& func_name,
                                            const UHDM::func_call* call_site);
    
    // Helper to handle recursive function calls with context
    RTLIL::SigSpec handle_recursive_call(FunctionCallContext& ctx,
                                         FunctionCallContext* parent_ctx);
    
    // Generate process for a specific function context
    RTLIL::Process* generate_process_for_context(const FunctionCallContext& ctx);
    
    // Evaluate function call at compile time (for initial blocks)
    RTLIL::Const evaluate_function_call(const UHDM::function* func_def, 
                                        const std::vector<RTLIL::Const>& const_args,
                                        std::map<std::string, RTLIL::Const>& output_params);
    
    // Helper to evaluate statements during compile-time function evaluation
    RTLIL::Const evaluate_function_stmt(const UHDM::any* stmt,
                                        std::map<std::string, RTLIL::Const>& local_vars,
                                        const std::string& func_name);
    
    // Helper to evaluate a single operand in compile-time context
    RTLIL::Const evaluate_single_operand(const UHDM::any* operand,
                                         const std::map<std::string, RTLIL::Const>& local_vars);

    // Helper to evaluate operations with constant values
    RTLIL::Const evaluate_operation_const(const UHDM::operation* op,
                                          const std::map<std::string, RTLIL::Const>& local_vars);
    
    // Helper to handle recursive function calls
    RTLIL::Const evaluate_recursive_function_call(const UHDM::func_call* fc,
                                                  const std::map<std::string, RTLIL::Const>& parent_vars);
    
    // Signal name extraction from UHDM
    bool extract_signal_names_from_process(const UHDM::any* stmt, 
                                         std::string& output_signal, 
                                         std::string& input_signal,
                                         std::string& clock_signal, 
                                         std::string& reset_signal,
                                         std::vector<int>& slice_offsets,
                                         std::vector<int>& slice_widths);
    
    // Encode a UHDM parameter value (type prefix + digits) as the 32 binary
    // chars after `s32'` in a $paramod cell-type name.  Uses std::stol (64-bit)
    // and preserves x/z, so a 32-bit all-ones value (`'1` -> BIN:111..1 = 2^32-1)
    // and don't-cares survive — std::stoi would overflow/throw and fall back to
    // zeros, making the instance cell type differ from the module definition.
    std::string encode_param_bits32(const std::string& value_type,
                                    const std::string& val_str);

    // A FOLDED parameter value in the two forms the $paramod naming uses: the
    // hierarchy-signature token and the `=...` suffix of the RTLIL module name.
    // A value of <= 32 bits keeps the historical encodings (decimal / `s32'`).
    // A WIDER one -- an unpacked `int` array parameter `'{3, 3, 0}`, 96 bits --
    // carries ALL its bits (`96'...`): as_int() kept only element [0], so
    // bsg_wormhole_router's `cord_markers_pos_p` '{3,3,0} and '{1,1,0} both
    // named `=s32'0` and two routers shared ONE paramod (black-parrot
    // bp_multicore: a 3-bit my_cord_i read as 1 bit).
    static std::string param_signature_value(const RTLIL::Const& c);
    std::string paramod_name_value(const RTLIL::Const& c);

    // Width extraction helpers
    int get_width_from_typespec(const UHDM::any* typespec, const UHDM::scope* inst = nullptr);
    // A VHDL selection of a value (`f(x)(3 downto 0)`), Surelog #4492.
    bool import_value_selection(const UHDM::hier_path* uhdm_hier,
                                const std::map<std::string, RTLIL::SigSpec>* input_mapping,
                                RTLIL::SigSpec& out);
    bool scope_param_value(const UHDM::parameter* p, RTLIL::SigSpec& val, int& left, int& right, int& ew);
    bool scope_param_slice(const UHDM::part_select* ps, const std::map<std::string, RTLIL::SigSpec>* input_mapping,
                           RTLIL::SigSpec& out);
    void retype_source_blackbox_cell(RTLIL::Cell* cell, const UHDM::module_inst* inst,
                                     std::string base_name);
    dict<RTLIL::IdString, RTLIL::Const> override_cell_params(const UHDM::module_inst* inst);
    // Overrides of an instance of an UNDEFINED module created as a
    // `$paramod\parent::name\...` stub, applied when the stub is resolved.
    std::map<RTLIL::Cell*, dict<RTLIL::IdString, RTLIL::Const>> undefined_paramod_cell_params_;
    RTLIL::SigSpec unpopulated_dyn_array_read(const UHDM::any* target);
    const UHDM::module_inst* declaring_instance_of_typeparam_default(
        const UHDM::any* typespec);
    // AllModules type-parameter DEFAULT typespec -> the VpiDefName of the
    // first module declaring it.  Built once on first use: the scan it
    // replaces walked every module's parameters on every width query and
    // took ~80% of read_uhdm's time on BlackParrot's whole-core rows.
    std::unordered_map<const UHDM::any*, std::string> typeparam_default_def_;
    bool typeparam_default_def_built_ = false;
    const UHDM::module_inst* declaring_instance_of_cloned_typespec(const UHDM::any* typespec);
    // Substitute a `parameter type` DECLARATION-DEFAULT typespec with the
    // instance-bound type (returns input unchanged when no binding applies).
    const UHDM::typespec* resolve_type_param_typespec(const UHDM::typespec* ts,
                                                      const UHDM::scope* inst = nullptr);
    // One resolution step (no fixed-point iteration); used only by the above.
        const UHDM::typespec* resolve_type_param_typespec_step(const UHDM::typespec* ts,
                                                      const UHDM::scope* inst = nullptr);
    // Materialize a whole-accessed / multi-dim unpacked array as ONE flat
    // canonical wire (product of all dims × element width) plus per-ROW
    // alias wires `name[k]` connected to its slices, stamping the
    // unpacked_* 2D metadata.  Returns the flat wire or null when the dims
    // don't fold.
    RTLIL::Wire* materialize_flat_struct_array(const std::string& name,
                                               const UHDM::VectorOfrange* ranges,
                                               const UHDM::any* inner_obj,
                                               const UHDM::any* src_obj);
    // Geometry of a (possibly multi-dim) unpacked/packed struct array
    // flattened to one wide wire: per-dimension (size, low) outer→inner, the
    // element struct typespec, and the element width.  Resolves via the
    // instance's Array_nets/Array_vars/Nets/Variables by NAME or the given
    // Actual_group object.  Returns false when not such an array.
    bool flat_struct_array_geom(const std::string& base_name,
                                const UHDM::any* actual_group,
                                const UHDM::scope* inst,
                                std::vector<std::pair<int,int>>& dims,
                                const UHDM::struct_typespec** st_out,
                                int* elem_w_out);
    // *final_member_ts (optional) gets the FINAL path member's actual typespec
    // (null if the path ended in an explicit packed slice) so callers can read
    // its declared range (e.g. a `logic [24:20]` field's non-zero low bound).
    bool calculate_struct_member_offset(const UHDM::typespec* ts, const std::string& member_path,
                                       const UHDM::scope* inst, int& bit_offset, int& member_width,
                                       const UHDM::typespec** final_member_ts = nullptr);
    
    // Memory analysis and generation
    void analyze_and_generate_memories(const UHDM::module_inst* uhdm_module);
    void create_memory_from_array(const UHDM::array_net* uhdm_array);
    void create_memory_from_array(const UHDM::array_var* uhdm_array);
    void create_memory_from_array(const UHDM::array_var* uhdm_array,
                                  const std::string& name_override);
    
    // Helper functions to reduce code duplication
    const UHDM::assignment* cast_to_assignment(const UHDM::any* stmt);
    RTLIL::SigSpec create_temp_wire(int width = 1);
    RTLIL::SigSpec create_eq_cell(const RTLIL::SigSpec& a, const RTLIL::SigSpec& b, const UHDM::any* src = nullptr);
    RTLIL::SigSpec create_and_cell(const RTLIL::SigSpec& a, const RTLIL::SigSpec& b, const UHDM::any* src = nullptr);
    RTLIL::SigSpec create_or_cell(const RTLIL::SigSpec& a, const RTLIL::SigSpec& b, const UHDM::any* src = nullptr);
    RTLIL::SigSpec create_not_cell(const RTLIL::SigSpec& a, const UHDM::any* src = nullptr);
    RTLIL::SigSpec create_mux_cell(const RTLIL::SigSpec& sel, const RTLIL::SigSpec& b, const RTLIL::SigSpec& a, int width = 0);
    bool is_vpi_type(const UHDM::any* obj, int vpi_type);
    void process_assignment_lhs_rhs(const UHDM::assignment* assign, RTLIL::SigSpec& lhs, RTLIL::SigSpec& rhs);
    std::string generate_cell_name(const UHDM::any* uhdm_obj, const std::string& cell_type);
    int incr_autoidx() { return design->twines().next_autoidx(); }
    // Parameterized module creation
    std::string create_parameterized_module(const std::string& base_name, RTLIL::Module* base_module);
};

// Specialized importers for different aspects
struct UhdmModuleImporter;
struct UhdmMemoryImporter;
struct UhdmFsmImporter;

YOSYS_NAMESPACE_END

#endif