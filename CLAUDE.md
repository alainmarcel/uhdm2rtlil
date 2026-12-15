# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

This is a Yosys frontend that converts SystemVerilog to RTLIL (Register Transfer Level Intermediate Language) via UHDM (Universal Hardware Data Model). The workflow is: SystemVerilog → Surelog → UHDM → UHDM Frontend → RTLIL → Yosys synthesis.

The Yosys submodule is pinned at **YosysHQ tag v0.71 + one fork patch**
(`third_party/yosys`, tracking alainmarcel/yosys branch
`v0.71-proc-dlatch-memo`): the proc_dlatch memoization of the
find_mux_feedback/find_mux_constant DAG walks, which are exponential on
shared mux subtrees without it (CVA6 cva6_tlb).  The patch is STILL not
upstreamed as of v0.71 (proposed as YosysHQ/yosys#6521) — when YosysHQ merges it, repoint `.gitmodules` to
https://github.com/YosysHQ/yosys.git.  **Rebasing it onto a new tag is a real
merge, not a fast-forward:** v0.70 added `active_bits` cycle detection (and v0.71 `$bwmux` handling) to the
same two functions (`enter_mux_bit()` hard-errors on a logic loop, with
`active_bits.erase()` on the way out), so keep BOTH — the memo lookup must stay
BEFORE `enter_mux_bit` (a memo hit then neither skips the erase nor masks a real
loop, because a bit on the active stack has not been memoized yet) and the
erase must stay on every exit path.  The shared `feedback_memo` is safe because
each `_rec` recurses only into itself, `make_inner` calls neither, and each
top-level wrapper clears it.  v0.70 requires **C++20**
(kernel/yosys_common.h hard-errors otherwise), so the plugin's
`CMAKE_CXX_STANDARD` is 20.  (v0.70 is the latest stable release as of
2026-10-14; Yosys has no "stable" branch — releases are tags.  0.69 → 0.70 removes only `read_xaiger2`, which this project never
  referenced, and `YOSYS_ENABLE_SLANG` survives — but THREE things the
  changelog does not mention cost real work, all three caught only by the full
  regression:
    * `VerilogFmtArg` lost `filename` / `first_line` for one
      `LogSourceLocation src` (one site, the `$display`/`$write` → `$print`
      path).  A kernel API change with no changelog entry at all.
    * `hierarchy`'s `get_module()` no longer skips every `$`-prefixed cell type
      as a black box: under `-check` it must be a KNOWN internal cell type.
      That exposed OUR latent bug -- `interface.cpp` emitted a "representative
      cell" for an interface instance typed `$paramod\<iface>\<params>` whose
      module is never created, an entirely empty cell (the interface's members
      are flattened into `\<inst>.<member>` wires and wired to the submodule
      directly).  0.69 silently ignored it; 0.70 hard-errors.  Six interface
      tests.  The cell is now emitted only when its type resolves to a module.
    * **0.70's read_verilog no longer parses `bind`** (`frontends/ast/ast_binding.h`
      deleted, genrtlil.cc -112 lines): `read_verilog -sv` now fails with
      `syntax error, unexpected TOK_ID` on a `bind` directive.  read_uhdm still
      reads it, so `bind_hier`, `BindModule`, `BindModuleWithInputPorts`,
      `BindModuleWithOutputPorts` and `bind_toplevel` moved from "formally
      equivalent vs read_verilog" to UHDM-only (still covered by the Verilator
      co-sim) -- which is exactly the regression's `Passing 654 -> 649` /
      `UHDM-only 595 -> 600` shift.  An UPSTREAM capability regression, not
      ours; their `*_from_verilog.il` artifacts can no longer be generated.
    * `build/extract_clocks_resets.so` was NOT rebuilt by the bump, because its
      CMake rule depended on the `yosys` TARGET (already built ⇒ no retrigger)
      rather than the installed binary.  It kept resolving against the old ABI
      until 0.70 changed `LogManager::formatted_string`'s signature, and then
      EVERY Verilator co-sim died with a `symbol lookup error` that the suite
      reported only as "1112 NEW sim-equiv warnings".  A plugin dlopened into
      yosys must depend on `${INSTALL_DIR}/bin/yosys`.
  0.68 → 0.69 removed nothing this project uses: coolrunner2/greenpak4
synth, nlutmap, `abc -retime/-noabc9/-abc2`, `logger -stderr`.)

**0.70 → 0.71 re-interned every identifier PER DESIGN** (kernel/twine.h,
docs/source/yosys_internals/idstring.rst): an `IdString` is now an index into
one Design's `TwinePool`, so it lost `str()` / `c_str()`, its `std::string`
constructor, and `log_id()`; `ID(x)` accepts only names in
`kernel/constids.inc`; `autoidx` is per design (`twines().next_autoidx()`);
`new RTLIL::Memory` needs its module.  Object names (`wire->name`,
`cell->type`) are `OwnedId` wrappers that still have `.str()` but not
`.c_str()`, and `Module` / `Design` methods (`wire()`, `addWire()`, ...) still
take strings.  The port (633 compile errors) goes through a small helper layer
at the top of `uhdm2rtlil.h`: `uid(str)` interns into the design being
imported, `ustr(id)` renders one, and `log_id(x)` is a macro with the old
meaning.  `uhdm_id_design` is set by `UhdmImporter`'s constructor, which is
sound because read_uhdm only ever imports into ONE design.  Two traps:
  * `merge_memwr_syncs()` recovers SOURCE order by sorting processes on their
    name's interning order.  That was `IdString::index_`; it is now
    `name.ref().untag().raw()`, the TwinePool node index (untagged: `raw()` keeps
    the public-name bit, which would sort every `\` name after every `$` one),
    allocated in bump order; twine GC runs only BETWEEN passes.
  * `ID("has_async_reset")` (a quoted argument) used to intern the literal
    `\"has_async_reset"` and now fails to compile; it is
    `uid("\\has_async_reset")`.  Both sides of every such private attribute are in
    this plugin, so the spelling change is safe.
  * `write_rtlil` now prints every module / wire / cell name as an opaque
    twine handle with the real name in a trailing comment
    (`module $pub@1058  # \t`, `cell $priv@1061 $pub@1059  # ...`).  Any
    script that parses RTLIL text matches NOTHING and stays green: the CVA6
    chip sweep reported `0 instances (uhdm), 0 (slang)` on its first 0.71
    run.  Every harness `write_rtlil` passes `-readable`, the pre-0.71 format
    (which `read_rtlil` still reads); keep it on any new one whose output a
    script or a human reads.

**v0.69 is CMake-only** (since v0.68) — the top-level Makefile is gone.  Our CMakeLists builds
Yosys via `cmake -B third_party/yosys/build … && cmake --build … && cmake
--install` (was `make CONFIG=gcc PREFIX=… install`), installing the yosys binary
+ yosys-config into `out/current/`.  The build passes
`-DYOSYS_ENABLE_SLANG=ON` (toggle: `-DUHDM2RTLIL_ENABLE_SLANG=OFF`) so the
vendored **sv-elab** SystemVerilog frontend is compiled into the yosys binary as
the built-in `read_slang` command — this replaces the standalone
povik/yosys-slang plugin as the 4-frontend matrix's `slang` column.  Building
slang compiles the bundled MikePopoloski/slang library, which needs **gcc ≥ 11**
and **CMake in the [3.28, 3.31] range**: ≥ 3.28 is required by slang, but CMake
**4.x cannot be used** because Surelog/UHDM's bundled capnproto still declares
`cmake_minimum_required(VERSION < 3.5)`, which CMake 4 rejects.  ubuntu-24.04's
default cmake 3.28 satisfies both; on ubuntu-22.04 (cmake 3.22) install a 3.28–
3.31 build (e.g. `pip install 'cmake==3.31.6'`, which lands in `~/.local/bin` on
PATH) or build with `-DUHDM2RTLIL_ENABLE_SLANG=OFF`.  NOTE the top-level project
must be *configured* with that cmake, because the vendored-Yosys build reuses the
same `CMAKE_COMMAND` for its nested `cmake -B third_party/yosys/build`.  The
matrix's default / golden frontend remains Yosys-native `read_verilog`.

**One allocator in the yosys process.**  The top-level CMakeLists forces
`SURELOG_WITH_TCMALLOC=OFF`: Surelog links tcmalloc when the system has it, the
plugin inherits that link from `surelog::surelog`, and the yosys binary that
`dlopen()`s the plugin uses glibc malloc -- a glibc block freed through tcmalloc's
interposed `free` aborts with `tcmalloc.cc:333] Attempt to free invalid pointer`,
nondeterministically (4-6 co-sim rows per regression under Yosys 0.69).  Do not
turn it back on for the plugin build.  The option alone is not enough: Surelog's
CMakeLists links tcmalloc whenever the `TCMALLOC_LIBRARY` cache entry is set (the
option only gates the `find_library`), so the top-level CMakeLists also forces
that entry to NOTFOUND -- a build tree that was ever configured with tcmalloc
found keeps linking it otherwise.  Check with
`readelf -d build/uhdm2rtlil.so | grep tcmalloc` (must be empty).

## Build Commands

```bash
# Standard build (Release mode)
make -j$(nproc)

# Debug build with detailed logging
make debug

# Rebuild after changing source files
cd build && make -j$(nproc)

# Quick rebuild of just the plugin
cd build && make uhdm2rtlil -j$(nproc)

# Full clean rebuild
make clean && make -j$(nproc)
```

## Running Tests

```bash
# Run a single test
cd test && ./test_uhdm_workflow.sh <test_name>
# Example: ./test_uhdm_workflow.sh simple_counter

# Run a test with debugging enabled
cd test/<test_name> && ../../out/current/bin/yosys -m ../../build/uhdm2rtlil.so -p "read_uhdm -debug slpp_all/surelog.uhdm"

# Run all internal tests
cd test && ./run_all_tests.sh

# Run formal equivalence check on a specific test
cd test && ./test_equivalence.sh <test_name>

# Generate UHDM from SystemVerilog for a test
cd test/<test_name> && /home/alain/uhdm2rtlil/build/third_party/Surelog/bin/surelog -parse -d uhdm dut.sv

# Run Yosys with UHDM frontend
cd test/<test_name> && ../../out/current/bin/yosys -m ../../build/uhdm2rtlil.so -p "read_uhdm slpp_all/surelog.uhdm; write_rtlil test.il"
```

## Architecture

### Core Components

The UHDM frontend is in `src/frontends/uhdm/` with these key files:

- **uhdm2rtlil.cpp/h**: Main entry point, UHDM design traversal, module hierarchy management
  - Contains `UhdmImporter` class with the main import flow
  - Key data structures: `name_map` (signal mapping), `gen_scope_stack` (generate blocks), `loop_values` (for loop variables)

- **module.cpp**: Module instantiation, port connections, wire/reg declarations
  - `import_module()`: Main module import function
  - `import_generate_scope()`: Handles generate blocks
  - Wire creation with proper escaping for special characters

- **process.cpp**: Always blocks, if-else, case statements, procedural assignments
  - `import_process()`: Converts always blocks to RTLIL processes
  - Handles clock/reset inference for flip-flops
  - Creates sync rules and switch statements

- **expression.cpp**: All expression evaluation - operators, parameters, references
  - `import_expression()`: Main expression handler
  - Parameter resolution including HEX/BIN formats
  - Loop variable substitution in generate blocks

- **memory.cpp** and **memory_analysis.cpp**: Memory inference and optimization
  - Detects memory patterns in always blocks
  - Handles asymmetric port RAMs
  - Shift register detection

### Key Patterns and Conventions

1. **Signal Naming**: 
   - Generate blocks create hierarchical names: `gen_loop[0].signal`
   - Escaped identifiers preserved: `\reset*`, `\q~`
   - Use `RTLIL::escape_id()` for all signal names

2. **Parameter Resolution**:
   - Parameters can have formats: `UINT:8`, `HEX:AA`, `BIN:1010`
   - Check `Actual()` and `Actual_group()` for parameter references
   - Fallback to `module->parameter_default_values`

3. **Generate Scope Management**:
   - Push/pop `gen_scope_stack` when entering/leaving generate blocks
   - Import both variables AND nets from generate scopes
   - Use `get_current_gen_scope()` for hierarchical naming

4. **Debug Mode**:
   - Enable with `-debug` flag: `read_uhdm -debug slpp_all/surelog.uhdm`
   - Adds extensive logging of UHDM traversal
   - Shows parameter resolution and expression evaluation

5. **AllModules vs TopModules (Elaborated Model)**:
   - Surelog provides two views: `AllModules` (flat definitions) and `TopModules` (elaborated hierarchy)
   - **AllModules types cannot be trusted** for signal attributes like signedness (`VpiSigned`), widths, and type information
   - Only the **Elaborated model** (from `TopModules`) contains the correct, fully-resolved signal types
   - When importing module definitions, always prefer data from the elaborated instances under `TopModules`
   - Example: A `wire signed` declared in SV may have `VpiSigned:1` on the elaborated `logic_net` but NOT on the AllModules version

6. **Port vs Net Typespec Inconsistency**:
   - In the elaborated model, a **port**'s typespec and the corresponding **net**'s typespec can point to **different** typespecs
   - Example: For `input reg8_t [0:3] in`, the port's `vpiTypedef` ref_typespec points to the full packed array `logic_typespec` (with `Elem_typespec` + Range `[0:3]`), but the net's `vpiTypespec` points to just `reg8_t` (the element type, 8-bit)
   - When both port and net information is needed (e.g., for packed array detection), store metadata as wire attributes during `import_port()` and read them back later in expression handling
   - The `Actual_group()` on a `bit_select` resolves to the net, not the port, so it inherits the net's (potentially incomplete) typespec

7. **Packed Multidimensional Array Typespec Variants**:
   - Surelog represents packed arrays in multiple ways depending on the SV source:
     - **Multi-range**: `logic [0:3][7:0]` → `logic_typespec` with `Ranges()->size() > 1`
     - **Elem_typespec**: `reg8_t [0:3]` → `logic_typespec` with `Elem_typespec()` pointing to element type and 1 Range
     - **Typedef alias**: `typedef reg8_t [0:3] reg2dim1_t` → `logic_typespec` with `Elem_typespec()` pointing to ANOTHER packed array typespec (which itself has `Elem_typespec`), and the Range is **redundant** (duplicated from the inner type)
     - **Declared dims over a typedef leaf**: `typedef logic [3:0] Idx; Idx [1:0][1:0] p` → `logic_typespec` with `Ranges()->size() == 2` **and** an `Elem_typespec` holding the 4-bit leaf.  The element is middle×leaf = 8 bits, so a reader that multiplies the ranges alone measures it as 2; and a `p[i][j]` read needs all THREE numbers (outer, middle, leaf) — collapse middle and leaf into one dimension and the select degenerates to ONE BIT.  `import_port` therefore stamps `packed_leaf_width` next to `packed_elem_width` (RSD `dispatchedSrcRegPtr`, test/packed_typedef_elem_leaf_width)
   - For typedef aliases, detect nested `Elem_typespec` chains: if `Elem_typespec()->Actual_typespec()` is a `logic_typespec` that itself has `Elem_typespec`, the outer Range must NOT be multiplied again
   - `ExprEval::size()` returns only the outer dimension count for Elem_typespec variants (e.g., returns 4 for `reg8_t [0:3]` instead of 32), so manual `element_width * range_size` calculation is required

8. **UHDM Inheritance and Typespec Access**:
   - `bit_select` extends `ref_obj` which has `Actual_group()` → returns the underlying `logic_net` or `logic_var`
   - Both `logic_net` (via `net` → `nets` → `simple_expr` → `expr`) and `logic_var` (via `variables` → `simple_expr` → `expr`) inherit `Typespec()` from the `expr` base class
   - `logic_typespec::Elem_typespec()` returns a `ref_typespec*`, which must be followed via `Actual_typespec()` to get the actual element typespec
   - UHDM dump uses shared objects: a typespec's full details (Ranges, Elem_typespec) may only appear once in the dump even if referenced from multiple places

## Common Issues and Solutions

### Test Failures
- Check `test/<test_name>/uhdm_path.log` for UHDM processing errors
- Compare `*_from_uhdm_nohier.il` vs `*_from_verilog_nohier.il` for differences
- Run with debug mode to trace parameter/expression issues

### Finding UHDM Types and Definitions

When working with UHDM objects, you need to know where to find type definitions:

1. **VPI Type Constants** (e.g., `vpiModule`, `vpiParameter`, `vpiOperation`):
   - Location: `third_party/Surelog/third_party/UHDM/include/vpi_user.h`
   - Contains all VPI standard type enums
   - Example: `#define vpiModule 32`, `#define vpiParameter 41`

2. **UHDM Object Class Definitions** (e.g., `module_inst`, `parameter`, `ref_obj`):
   - Location: `build/third_party/Surelog/third_party/UHDM/generated/uhdm/<object_name>.h`
   - Example: `build/third_party/Surelog/third_party/UHDM/generated/uhdm/module_inst.h`
   - Contains class methods like `VpiName()`, `Actual()`, `Actual_group()`, etc.

3. **UHDM Headers to Include**:
   - Main include: `#include <uhdm/uhdm.h>`
   - This pulls in all necessary UHDM types and the visitor pattern

4. **Inspecting UHDM Content**:
   - **Important**: To inspect the actual UHDM content for a test, look at the `uhdm_path.log` file
   - This file contains the textual representation of the UHDM tree that shows all objects and their properties
   - Located at: `test/<test_name>/uhdm_path.log`
   - Alternatively, use: `uhdm-dump slpp_all/surelog.uhdm` to manually dump UHDM content
   - The uhdm-dump tool is at: `build/third_party/Surelog/third_party/UHDM/bin/uhdm-dump`

### Adding New Features
1. Identify UHDM node type in the UHDM dump (use `-d uhdm` with Surelog)
2. Find the VPI type constant in `vpi_user.h` and object class in `generated/uhdm/`
3. Add handler in appropriate file (expression/process/module)
4. Create test case in `test/` directory
5. Run workflow test to validate equivalence

### Known Failing Tests — two lists, and which one to use

A bug that cannot be fixed immediately is still worth a LOCAL TEST: the repro
stops being re-derived from scratch, and the suite stays green while tracking
it.  There are two lists, and they are not interchangeable.

* **`test/failing_tests.txt`** — the whole test is expected to fail.  Internal
  tests match by bare directory name; upstream yosys tests keep their
  yosys-relative source path WITH the extension (`arch/nanoxplore/meminit.v`),
  because they are recorded as `run/arch/nanoxplore/meminit`.
* **`test/slang_miter_expected_fail.txt`** — the test reads fine but its
  `test_slang_equiv.ys` miter (read_uhdm vs read_slang) finds a counterexample.

Prefer the SLANG MITER list for anything involving **type parameters or packed
struct parameters**: `read_verilog` cannot parse those at all, so the ordinary
verilog-vs-uhdm comparison is vacuous — it reports "No logic gates - comparing
constant wire values" and passes on nothing.  The miter is then the only real
gate.  `test/typeparam_struct_member_width` was tracked there until its width
bug was fixed, and its `test_slang_equiv.ys` is still the only real check it
has.

Both lists are RATCHETS: a test listed in either that starts passing is
reported as an UNEXPECTED SUCCESS, so the entry must be removed in the same
commit that fixes the bug.  Every entry states why it fails and what was
already ruled out.

### Signedness Handling

- **Net signedness**: Check both `logic_typespec->VpiSigned()` AND `uhdm_net->VpiSigned()` directly (Surelog may set it on either)
- **Operation signedness**: Must propagate from operand wires to cell parameters (`A_SIGNED`/`B_SIGNED`) and output wires
- **Port sign extension**: Yosys hierarchy pass sign-extends based on `wire->is_signed` on the connected signal
- **Signed constants at ports**: Create a signed intermediate wire so the hierarchy pass knows to sign-extend
- **Process assignment sign extension**: `import_assignment_comb` must check `rhs.is_wire() && rhs.as_wire()->is_signed` and call `extend_u0(size, rhs_is_signed)` — applies to ALL three overloads of `import_assignment_comb` and to `import_assignment_sync`

### Generate Scope Variable Initialization

- In UHDM, `integer x = -1;` in a generate scope stores the initializer in `variables::Expr()` (`vpiExpr`), NOT as a statement inside the always block
- `import_gen_scope` must call `var->Expr()` and create `module->connect(wire, import_expression(init_expr))` to drive the wire with its initial constant value
- Without this, the wire is undriven (X) and any expression using it produces incorrect results

### Temp Wire Dedup Key in `import_always_comb`

- For full-wire assignments (non-part-select), the `dedup_key` must use the actual RTLIL wire name (e.g., `test_integer.a`) not the bare local variable name (e.g., `a`)
- Without this fix, two generate blocks with the same-named local variable (`a`) both try to create `$0\a`, causing "Temp wire already exists" error
- Fix: for non-part-select, get `first_chunk.wire->name.str()` from `lhs_spec.chunks()` and use that as the dedup key (same approach already used for part-selects)

### Constant Type Inference

- `VpiConstType()` can return 0 (undefined) while `VpiValue()` has the correct prefix (`UINT:`, `BIN:`, etc.)
- Added fallback type inference from value string prefix in `import_constant()` (`expression.cpp`)

### Surelog Const-Folded Function Results: Signed BIN Constants

- When Surelog evaluates a function call at compile time (elaboration), it may store the result as a `BIN` constant with `vpiSize` equal to the function return type width
- If the function body assigns a **signed parameter** to the return variable (e.g., `func1 = inp` where `inp` is `input reg signed inp`), Surelog stores the raw bit value without sign-extension (e.g., `BIN:1, vpiSize:2` instead of `BIN:11, vpiSize:2`)
- The constant's `vpiTypespec → ref_typespec → logic_typespec` will have `VpiSigned():true` even when the constant value string is shorter than `vpiSize`
- Fix in `import_constant()` (`expression.cpp`): for `vpiBinaryConst` with `size > const_val.size()`, check `uhdm_const->Typespec()->Actual_typespec()->VpiSigned()` and if true, use `extend_u0(size, true)` (sign-extend) instead of zero-extending
- Pattern: `input reg signed inp` → `VpiSigned:1` on the typespec of the resulting folded constant

### Fill Constants (`'0`, `'1`, `'x`, `'z`) — Unbased Unsized Literals

- UHDM: `VpiSize() == -1`, `VpiValue() == "BIN:1"` for the `'1` fill constant
- `import_constant()` returns a 1-bit `SigSpec(S1)` — must NOT be zero-extended at assignment sites
- Fix in `import_assignment_sync()` (`process.cpp`): detect fill-ones before importing RHS, then replicate `S1` to the full LHS width instead of calling `extend_u0()`
- Fix in `interpreter.cpp` `evaluate_expression`: return `-1LL` for `'1` fill constants so `RTLIL::Const(-1, width)` produces all-ones in `import_initial_interpreted`
- Pattern: check `c->VpiSize() == -1 && std::string(c->VpiValue()) == "BIN:1"` at the assignment site

### Parameterized Module Instance Naming in Generate Scopes

- When `import_instance` tries to find the RTLIL module name prefix in `VpiFullName()`, it FAILS for parameterized modules (e.g., `$paramod\RippleCarryAdder\N=...` vs path `work@Top.gen[0].adder.addbit[0].unit`)
- Fix: if the RTLIL prefix match fails, try `current_instance->VpiFullName()` as the prefix (always an ancestor of the child's path) → extracts `addbit[0].unit` correctly
- Last resort fallback: `get_current_gen_scope() + "." + VpiName()` for deeply nested cases

### Constant Folding in Generate Scopes

- `import_operation` only folds all-const operations when `!loop_values.empty() || getCurrentFunctionContext() != nullptr`
- Generate-scope parameters (e.g., loop variable `i` in `addPartialProduct[i]`) resolve to constants via `VpiValue()` on the `parameter` object, but they do NOT set `loop_values`
- Fix: also fold when `!gen_scope_stack.empty()` — needed for indexed part-selects like `PP[(i-1)*(i+2*M)/2 +: M+i]`

### Function-Local Localparam Resolution (`localparam A = 32 - 1` inside functions)

- For `localparam A = expr` inside a function, Surelog does NOT set `parameter->VpiValue()` or `parameter->Expr()`
- Instead, the value expression is stored in `parameter->VpiParent()` → `param_assign->Rhs()`
- Fix in `import_ref_obj` (expression.cpp): when `VpiValue()` is empty and `Expr()` is null, check `param->VpiParent()` for a `param_assign` (UhdmType = `uhdmparam_assign`), then evaluate `pa->Rhs()` via `import_expression`
- Added `#include <uhdm/param_assign.h>` to expression.cpp
- Part-select LHS handler in `process_stmt_to_case`: `func3[A:B] = inp[A:B]` — the `part_select` node's ranges are `ref_obj` → parameter, and this resolution path is now needed
- `scan_for_direct_return_assignment` intentionally does NOT detect `uhdmpart_select` LHS — leaving `has_return_assignment = false` so the result wire is zero-initialized before the part-select writes its bits (correct for partial assignments)

### Equivalence Checking: Dead Wire Circular Dependencies

- When UHDM and Verilog synthesize differently (e.g., `gB → PP[0]` vs `PP[0] → gB`), `equiv_make` creates circular equiv cells that `equiv_induct` cannot resolve
- Fix in `test_equivalence.sh`: add `opt -purge` before `design -stash` for both gold and gate — removes dead wires (unused signals) that cause the circular dependency

### Equivalence Checking: Public-Typed Built-In Gates After write_verilog Round-Trip (Yosys 0.64+)

- `synth -auto-top; write_verilog -noexpr` escapes built-in gate cell types to public Verilog identifiers (`\$_MUX_`, `\$_AND_`, …); reading the synth output back creates cells of *public* type
- Yosys 0.64's `equiv_induct` aborts with "No SAT model available for cell …" because satgen only models the internal `$_MUX_`/`$_AND_`/etc. (in v0.62 this was just a warning, so the test passed despite some unmodelled cells)
- Yosys 0.64's abc default mapping prefers `$_MUX_` heavily where v0.62 used `$_ANDNOT_`/`$_ORNOT_`, so this hits any synth output containing muxes (e.g. the `rotate` test)
- Fix in `test_equivalence.sh`: after `equiv_make` (which pairs gold/gate by structure while they still reference the simcells library stubs from `read_verilog -lib +/simcells.v`), run `chtype -map \$_AND_ $_AND_` (and friends — `NAND`, `OR`, `NOR`, `XOR`, `XNOR`, `NOT`, `ANDNOT`, `ORNOT`, `MUX`, `NMUX`) to convert the public-typed cells back to their internal counterparts so satgen has SAT models for `equiv_simple` and `equiv_induct`

### Typed Net Declarations (`wand integer`, `wor typename`, etc.)

- Surelog bug: `compileNetDeclaration` overwrites the net keyword (e.g., `paNetType_Wand`) with the data type (e.g., `paIntegerAtomType_Integer`) in `m_type`, losing the original net type
- Fix: Added `m_subNetType` field to `Signal.h` to preserve the original net keyword separately
- `CompileHelper.cpp` `compileNetDeclaration`: calls `sig->setSubNetType(subnettype)` when `subnettype != slNoType` after creating the Signal
- `NetlistElaboration.cpp` `elabSignal`: reads `netKeyword = sig->getSubNetType()`, forces `isNet=true` when set, and uses `netKeyword` for all `getVpiNetType()` calls
- `ElaborationStep.cpp` `bindPortType_`: for typedef-named logics, calls `sig->setType(paIntVec_TypeLogic)` which OVERWRITES `m_type` — that's why `m_subNetType` as a separate field is essential
- `module.cpp` `import_net`: added `wiretype` attribute for `logic_typespec` with non-empty `VpiName` (handles typedef'd logic nets like `wire`/`wand`/`wor` with a typename)
- Result: `wand integer` and `wand typename` correctly appear as `logic_net` with `VpiNetType=vpiWand=2` in TopModules

### Always FF RTLIL Process Structure (`import_always_ff`)

- **Goal**: `import_always_ff` must produce a proper RTLIL process with `switch`/`case` structure inside the body (matching the Verilog frontend), NOT mux cells outside the process
- **Old approach** (wrong): `import_statement_sync` → `pending_sync_assignments` → flat mux-cell chains; produced 109 gates vs Verilog's 83 for a simple FSM
- **New approach** (correct): same `$0\temp-wire` + `import_statement_comb` pattern as `import_always_comb`, but with a posedge sync rule instead of STa
- **Non-blocking semantics**: `in_always_ff_body_mode = true` flag suppresses `current_comb_values` reads/writes during body processing; ensures all RHS expressions see original register values (not updated `$0\` values), matching SystemVerilog's non-blocking assignment semantics
  - Guards in `emit_comb_assign`: skip `current_comb_values[signal] = rhs` when flag is set
  - Guards in `import_assignment_comb`: skip passing `&current_comb_values` to `import_expression` when flag is set
- **Hold defaults**: add `$0\x = \x` to `root_case.actions` for ALL assigned signals before body processing; ensures registers hold value when conditionally assigned; body's unconditional assignments override the hold via later entries in `root_case.actions`
- **Structure**: `root_case.actions` (defaults) → `switch` statements (from body) → `sync posedge \clk: update \x $0\x`
- **`in_always_ff_context`** flag (separate): still used for assertion handling; not the same as `in_always_ff_body_mode`

### For Loop Unrolling in Always Blocks

For loops inside `always` blocks are compile-time unrolled using `loop_values`:

1. **Variable type matters for init detection**:
   - Local `for (int i = 0; ...)` uses `vpiRefVar` in init LHS
   - Module-level `integer k; ... for (k = 0; ...)` uses `vpiRefObj` in init LHS
   - Both must be handled when parsing the init statement to set `can_unroll = true`

2. **`extract_assigned_signals` (process_helper.cpp)** needs a `vpiFor` case so that signals assigned inside loops (e.g. `q[k]`) are detected and proper `$0\q` temp wires are created; set `lhs_expr = nullptr` for dynamic-index signals (they need full-width temp wires)

3. **`import_always_comb`**: handle `lhs_expr == nullptr` by looking up the full wire by name instead of calling `import_expression(nullptr)`

4. **`import_part_select` and `import_indexed_part_select` (expression.cpp)**: check `loop_values.count(base_signal_name)` **before** wire lookup; if found, return `RTLIL::Const(loop_val, width)` as the base — `k[1:0]` is a `vpiPartSelect` node (VpiName="k"), not a reference

5. Always call `loop_values.clear()` at the end of `import_always_ff` and `import_always_comb`

### `$display` / `$write` System Tasks in Always Blocks

- UHDM represents `$display(a, b, y)` as a `sys_func_call` node (VPI type 56 = `vpiSysFuncCall`), VpiName=`$display`
- Arguments accessed via `Tf_call_args()` (returns `VectorOfany*`; each cast to `const expr*`)
- Implementation: `import_display_stmt(call, proc_root_case, active_case)` in `process.cpp`
  - Creates a `$print` RTLIL cell with `TRG_WIDTH=0`, `TRG_ENABLE=false` (for `always @*`)
  - EN wire default=0 added to `proc_root_case->actions`, EN=1 added to `active_case->actions`
  - Uses Yosys `Fmt::parse_verilog()` to build FORMAT string from argument list
  - `$display` appends `\n` (via `fmt.append_literal("\n")`), `$write` does not
- Handler in `import_statement_comb(Process*)` (unconditional): passes `&proc->root_case` for both root and active
- Handler in `import_statement_comb(CaseRule*)` (inside `if`): uses `current_comb_process->root_case` as root, `case_rule` as active
- `UhdmImporter::last_effect_priority` (initialized to 0): decremented per `$print` cell (same as genrtlil.cc)
- Net declaration initializers (`reg a = 0`): set `\init` attribute on wire, NOT an init process
- Without `$print` cell, `$display` logic has no output consumer → `opt` removes all logic → 0 gates

### Package Parameter Resolution in Compile-Time Evaluator (`evaluate_single_operand`)

- When `evaluate_single_operand` encounters a `ref_obj` not in `local_vars`, it may be a package parameter (e.g., `X` from `P::X = 3` referenced in function body `f = i * X`)
- Fix in `functions.cpp` `evaluate_single_operand`: after failing `local_vars` lookup, check `ref->Actual_group()` — if it is a `parameter`, parse its `VpiValue()` string (`"UINT:3"`, `"HEX:..."`, `"BIN:..."`) into a `RTLIL::Const`
- Without this fix: `i * X` evaluates to `i * 0` → function returns wrong value (0 instead of 9 for `f(3)`)

### Initial Block with Task Call

- `import_initial` selects the import path based on control-flow analysis; `vpiTaskCall` at the top level is not control flow, so the sync path was chosen — which has no `case vpiTaskCall` handler
- Fix: detect `stmt->VpiType() == vpiTaskCall` and route to `import_initial_comb`; this allows `import_task_call_comb` to inline the task body and drive the output argument wire
- Pattern: `initial P::t(a)` where task `P::t` has `output integer x; x = Y;` → `a` is driven with the constant value `Y`

### Concurrent Assertions (`assert property`) in Module Scope

- UHDM stores `assert property (expr)` as `assert_stmt` nodes under `module_inst->Assertions()` (type `VectorOfconcurrent_assertions*`)
- Each `assert_stmt` has `VpiProperty()` → `property_spec` → `VpiPropertyExpr()` → the boolean expression
- Fix in `uhdm2rtlil.cpp` `import_module`: after importing processes, iterate `Assertions()`, cast to `assert_stmt`, evaluate the property expression via `import_expression`, and create a `$check` cell with `FLAVOR="assert"`, `EN=1'h1`, `TRG_WIDTH=0`
- Include `<uhdm/assert_stmt.h>` and `<uhdm/property_spec.h>` (added to `uhdm2rtlil.h`)

## Debugging X-Propagation in Large Designs (the rp32 SoC)

When a big design (the degu SoC) reads cleanly but its outputs (`gpio_o`) sit at
X or never toggle, it is almost always **one undriven net (X) that fans out**.
Find that net with a mix of structural inspection and simulation — do NOT guess.
General rule: **reproduce the X in the smallest possible DUT first** (that is why
the interface delay-line gap was reproduced in `test/iface_gen_delay` before
touching the SoC), then confirm on the SoC.

### 1. Structural — find undriven nets directly (fastest, do this first)

```bash
cd test/rp32_r5p_degu_soc_top
../../out/current/bin/yosys -m ../../build/uhdm2rtlil.so -p '
  read_uhdm slpp_all/surelog.uhdm
  hierarchy -check -top r5p_degu_soc_top
  write_rtlil top_hier.il      # pre-flatten: keeps \iface.sig names readable
  flatten; opt_clean
  check                        # reports "found N problems": undriven + multidriven wires
  write_rtlil top_flat.il'
grep -nE "1'x|connect .* [0-9]+'x" top_hier.il | head   # explicit X drivers
```

- `check` prints every **undriven** and **multi-driven** wire — the undriven one
  feeding your dead output is the smoking gun.
- Grep the *hierarchical* IL for `connect \sig 1'x` (or an all-`x` const): an
  interface array element left at `1'x` (e.g. `\tcb_ifu.req_dly [75] 1'x`) means
  a driver (a gen-scope assign / always_ff) was never imported.
- Compare a good vs bad net's fan-in: a wire that appears only on the LHS of a
  `connect ... 1'x` and never as a cell output is undriven.

### 2. Backward-slice the driver cone from a known-bad net

```
# inside yosys, after flatten:
select -set bad w:*tcb_ifu*rsp*rdt*        # the X output
select @bad %ci*                            # its full fan-in cone
select @bad %ci*  %a  -list                 # list the cone's wires/cells
dump  @bad %ci2                             # 2 levels of driver logic
```

`%ci` = fan-in cone (one hop), `%ci*` = transitive. Walk outward until you reach
the first wire with **no driving cell** — that is where the missing logic is.

### 3. Simulate to see WHEN / WHICH register goes X (yosys `sim`)

```
read_uhdm ...; hierarchy -top r5p_degu_soc_top
proc; flatten; memory_collect
delete t:$check t:$print t:$assert; opt_clean
sim -clock clk -reset rst -rstlen 8 -n 400 -vcd soc_sim.vcd -w soc_sim
```

- **Do NOT use `memory -nomap` / `opt_mem` when the design has an initialized
  ROM** (imem `$readmemh`): `opt_mem` trims a read-only memory to its "used"
  width (imem 32→27 bits) and MANGLES the `$meminit` (0x800200B7 → 0x400102D),
  so the fetched instruction reads as garbage/X. Use plain `memory_collect`,
  which keeps `WIDTH 32` and the correct `INIT`. Verify: the imem `$mem_v2`
  must show `WIDTH 32` and `INIT` low-32 = `0x800200B7`.
- **`flatten` is required for `sim` to apply the memory init** to a combinational
  `$memrd` — without it the read returns 0/X even with a correct `$meminit`.
- Open `soc_sim.vcd` in gtkwave; sort by first-X transition time. The earliest
  register that latches X (whose D input traces back to an undriven net) is the
  root, not the many downstream signals it poisons.
- For a self-checking run add `-assert`; `sim` halts at the first failed `$check`.

### 4. Verilator co-sim + VCD (RTL vs UHDM-netlist divergence)

The harness `test/test_sim_equivalence.py <test> --cycles N` builds
`test/<test>/sim_equiv/` with the **original RTL** (`wrapper.sv`) and the
**UHDM-synth netlist** (`dut_netlist.v`) side-by-side under `tb.sv` + random
stimulus, and prints the first mismatching cycle + signal to `sim_equiv.log`.

- To capture waveforms, run verilator with `--trace` (add to `run_verilator`'s
  flag list) and `$dumpfile/$dumpvars` in `tb.sv`, then diff the RTL-side vs
  netlist-side signal in gtkwave: the signal that is X on the **netlist** side
  but defined on the **RTL** side localizes the frontend gap (a dropped driver);
  X on both sides is usually a Verilator X-pessimism artefact, not a UHDM bug.
- **Adjudicate real-vs-artefact** with the SAT-from-reset miter
  (`test/triage_cosim.py`, or the `verify-uhdm-equivalence` skill): if the miter
  proves UHDM == Verilog, the co-sim X is a sim artefact; if NON-EQUIVALENT, it
  is a genuine dropped/incorrect driver to fix in the frontend.

### 5. Localize to a submodule / interface signal

SoC X almost always traces to one interface signal or submodule port. Once
step 1–2 name it (e.g. `tcb_ifu.req_dly[DLY]` undriven), read just that subtree
(`uhdm-dump slpp_all/surelog.uhdm | grep -A… <signal>`) to see whether Surelog
even emitted the driver, then build a minimal DUT reproducing it before fixing
the importer. `uhdm_path.log` in the test dir is the textual UHDM tree for that.

## Localising a sweep co-sim divergence: the INTERNAL PROBE pass

The co-sim prints the OUTPUT that diverges, which on a large module is many
layers downstream of the cause -- `HWSTRB` for cvw wallypipelinedcore,
`vrf_wbe_o` for snitch spatz_vfu, `cfg_rdata_o` for cheshire
axi_rt_unit_top_synth.  Guessing the construct from an output name does not
scale: six minimal repros written from three of those names all PASSED on both
readers.  Probe the internals instead.

```bash
# 1. dump a VCD of the DUT subtree from every side
cd test && COSIM_PROBE=1 python3 ext_ip/ext_flow.py <family> <module>
#    (or directly: python3 netlist_cosim.py ... --probe)

# 2. name the signals that diverge EARLIEST
python3 probe_diff.py ext_ip/work/<family>/<module>/cosim

# 3. read one of them on each side, around that time
python3 probe_signal.py ext_ip/work/<family>/<module>/cosim \
        'regbus_guard.select' --from 0 --to 30000
```

`probe_diff.py` reports read_slang as the adjudicator: a signal where WE differ
from the RTL and slang agrees with it is ours; one where both differ is a
harness or modelling artefact and is listed apart.  `probe_signal.py` drives
`vcd-mcp` (tools/vcd_mcp.cpp, built by the top-level CMake into
`build/vcd-mcp`), which indexes a trace once and answers windowed queries
with binary searches; `--serve` keeps it resident across questions.

Three things this pass had to get right, each of which silently breaks it:

* **`--probe` must NOT flatten the netlist.**  Flattening is what makes the
  co-sim fast, but it turns every internal wire into one escaped `a.b.c`
  identifier, and only the unflattened netlist carries real hierarchy --
  which is what makes its names match the RTL's paths.  (Verilator 5.048
  also could not TRACE such names once they were long enough to be
  hash-shortened: `Internal Error: ../V3String.cpp:657: String not in reverse
  hash map '__Vhsh...__BRA__63__03a9__KET__'` under `--trace` and
  `--trace-fst` alike.  Fixed in 5.054, which CI pins since 2026-11-19 -- the
  cv32e40s `*_obi_interface` flat netlists crash 5.048 and trace on 5.054 --
  so the pavona `cs_trace_prep.py` renamers are no longer required either.)
* **One cause fans out.**  The first run on axi_rt_unit_top_synth reported 134
  diverging signals -- the same wire aliased at two scopes plus everything
  downstream.  probe_diff groups by (rtl series, uhdm series) and keeps the
  shallowest name, which collapsed those 134 to 4.
* **A divergence AT t=0 is real** (a reset or initial value that never reaches
  the netlist), so `--settle` defaults to -1.  It defaulted to 0 against a
  `t <= settle` test and reported ZERO divergences on a row that provably has
  one.

Worked example: axi_rt_unit_top_synth's `cfg_rdata_o` reads 0 where the RTL
gives `'hbadca51e`.  The pass names
`i_axi_rt_unit_top.i_axi_rt_regbus_guard.select` = `0x1` on the RTL and `0x2`
on ours at t=0 -- at reset we route the regbus to the special-register port
where the RTL routes it to the error slave.  Three hypotheses (the ERR_VAL
override not binding, `('1 << 2)` mis-sized in isolation, and localising via
the guard submodule -- which elaborates at `SubAddrWidth = 0` standalone and is
therefore meaningless) had all been disproven before this named it in one run.

## Undriven Nets: what they mean, and why read_uhdm does NOT X-fill them

An undriven net in the read_uhdm netlist is either a DROPPED DRIVER (our bug)
or a net the SOURCE never assigns (not our bug).  Decide which before chasing
one: grep the RTL for an assignment to that net.

`read_slang` shows 0 undriven for the second kind because it materialises a
CONSTANT X for a net the source never assigns -- a constant has a driver, so
`check` stays silent.  We leave it dangling.  Same X, different bookkeeping.

Source-level cases found so far (NOT frontend bugs):

| design | net | why |
|---|---|---|
| cva6 `wt_axi_adapter` | `axi_wr_data[1]` | declared `[AxiNumWords-1:0][AxiDataWidth-1:0]`, only `[0]` ever assigned (64 bits) |
| pavona `acc_alu_bignum` | `ispr_rdata_no_intg_mux_in[15]` | 17 entries, 16 assigns; `IsprKmacPartialW` has none (256 bits, 2048 per chip) |
| ibex `ibex_tracer` | `file_name`, `trace_log_enable` | `string` + `$value$plusargs` -- simulation constructs |
| hdl-util `packet_picker` | `subs[255:0][3:0]` | sparse table, a handful of the 256 packet types implemented |
| verilog-ethernet `xgmii_interleave` | `output_xgmii_dc[72]` | declared `[72:0]` = 73 bits, but the RTL drives only `[71:0]` (8 lanes x 9 bits); the 73rd bit has no assignment anywhere |
| PULP axi `axi_lite_lfsr` | `i_axi_opt_lfsr_r.data_i` (64) | the read-side `axi_opt_lfsr` instance leaves `.data_i ( /* NOT CONNECTED */ )` with `inp_en_i` tied to 0; an unconnected input port has no driver |
| cva6 `trigger_module` | every `*_q[i]` register (1044) | written only under `if (CVA6Cfg.SDTRIG)`; the sweep config has `SDTRIG: 0`, so no arm ever assigns them |
| cva6 `id_stage` | `dcache_req_ports_o` (207) | driven only by `zcmt_decoder_i` inside `if (CVA6Cfg.RVZCMT)`; the else arm never assigns it and the config has `RVZCMT: 0` |
| cva6 `cva6_hpdcache_if_adapter` | `cva6_amo_resp_o`, the flush FSM, most of `cva6_req_o` (130) | assigned only in the store-port arm; the sweep instantiates `IsLoadPort = 1` |
| cva6 `control_mvp` (and `div_sqrt_top_mvp`, `nrbd_nrsc_mvp`, `fpnew_divsqrt_multi` above it) | `Iteration_cell_sum_AMASK_D[3]`, `Iteration_cell_carry_D[3]` (4) | the iteration-cell generate loop runs `i <= Iteration_unit_num_S` (= 2'b10, cells 0..2), but `Sqrt_quotinent_S` under `case (Format_sel_S)` reads all four `[0..3]`; element 3 has no driver anywhere |
| XS-Verilog-Library `int64_div_cla3` | `rem[62][63]` | `rem` is triangular (`rem[i][i:0]` assigned per stage) and the last stage reads the whole `rem[62]`, including its never-assigned bit 63 (int64_div_cla3.sv:892) |
| cva6 `zcmt_decoder` | `req_port_o.address_index`, `.address_tag` (64) | assigned only under `if (CVA6Cfg.IS_XLEN32)` inside the IDLE arm of the always_comb (no default); the sweep config is RV64 |
| cva6 `wt_cache_subsystem` | `i_adapter.i_axi_shim.wr_data_i` (64) | the `wt_axi_adapter` row above, seen through its parent |
| cva6 `std_nbdcache` (and `std_cache_subsystem`) | `valid_dirty_sram...i_tc_sram.wdata_i` (48) | `dirty_wdata` is `4*DCACHE_DIRTY_WIDTH` = 64 bits but the generate assigns only bits `[8*i]` (dirty) and `[8*i+1]` (valid) of each byte |
| cva6 `cva6_ptw` | `bad_gpaddr_o` (41), `shared_tlb_update_o.v_st_enbl` (1) | `bad_gpaddr_o` is assigned only under `if (CVA6Cfg.RVH)` (config `RVH: 0`); `v_st_enbl` is never assigned anywhere in the ptw |
| cva6 `cva6_mmu` (and `ex_stage`, `load_store_unit`) | `csr_hs_ld_st_inst_o` | assigned only inside `if (CVA6Cfg.RVH)` in the always_comb; config has `RVH: 0` |
| cva6 `macro_decoder` | `itype_inst` minus `.imm` (20) | only the `imm` field of the `riscv::itype_t` local is ever assigned; the struct is read whole |
| cva6 `hwpf_stride` | `hpdcache_req_o.pma.wr_policy_hint` (3) | the continuous-assign block sets every other field of the request and never this one |
| cva6 `hpdcache_ctrl` | `prop_core_req_size_max`, `prop_core_req_be_align` (1 each) | SVA `property` names, same class as the caliptra row below |
| rp32 `r5p_degu` / `r5p_degu_soc_top` / `r5p_mouse_soc_top` / `soc_vfriendly` | `tcb_lsu.req.byt` (4), mouse also `.ctl` (2) | `r5p_lsu` drives `siz`, never `byt` (the byte enables are derived downstream); the mouse config has `CTL: 0`, so `logic [CFG.BUS.CTL-1:0] ctl` is the degenerate `[-1:0]` and no core drives it |
| caliptra | `unused_assert_connected` etc. | assertion hooks / SVA property names -- they vanish once `delete t:$check t:$assert` runs, which the sweeps DO.  Measuring without that step reports ~69 phantom undriven nets on caliptra_top_flat |

**How the sweeps tell the two apart (2026-09-28):** read_uhdm stamps
`(* uhdm_src_lhs *)` on every wire the source assigns somewhere in the module
(any procedural or continuous LHS, a select's base, a child instance's output
actual -- collected by `collect_proc_elem_written`), and the sweeps'
`_undriven_check` / `_il_check` / ext_flow check end with
`select -list a:uhdm_src_lhs`.  An undriven net WITHOUT the attribute is one
the RTL never assigns (this table) and is reported as
`✅ 0 undriven (N never assigned in the source)`; an undriven net WITH it is a
driver the reader dropped and stays `❌ N undriven`.  test/src_lhs_attr gates
the marking with a `test_structural.ys`.

DO NOT try to X-fill undriven nets inside read_uhdm.  It was attempted and
reverted: a correct driver analysis is not available at read time, because
`hierarchy` has not resolved cell port directions or paramods and `proc` has
not turned processes into drivers.  Three approximations were measured, each
broken in a different way:

  * `SigMap`-based driven set -- canonicalises aliased wires, so an undriven
    per-element wire assembled into a driven flat array (`connect \arr
    {e2 e1 e0}`) looks driven.  Filled nothing on the motivating pavona case.
  * `cell->output()` for direction -- always false before `hierarchy` for a
    user module, so instance-driven nets (multiplier's `S[i]`, driven by a
    `FullAdder` instance output) looked undriven and were X'd over.
    **69 tests failed.**
  * skip AllModules-definition-only modules -- the generate content of
    `\RippleCarryAdder` lives in its `$paramod` copies, so the plain module is
    undriven at read time yet still used by `hierarchy`.  Still broken.

If slang parity is wanted, do it AFTER `hierarchy` (yosys's
`setundef -undriven -undef` already does exactly this), never in the frontend.
### Net-Declaration Initialisers Live Only on the ELABORATED Instance

`wire t = a & b;` is a continuous assignment, but Surelog does not put it in
the module DEFINITION: `NetlistElaboration::elabSignal` turns the initialiser
into a `cont_assign` (with `VpiNetDeclAssign` set) on the elaborated INSTANCE
only.  The AllModules definition of that module has the net and no driver for
it at all -- not even a `vpiExpr` on the net to fall back on.

Module BODIES are imported from the definition (the elaborated pass only
creates cells), so a top module kept its initialisers and every CHILD module
silently lost them.  Hand-written RTL barely notices because it drives with
`assign`; generated RTL is destroyed, because firtool emits nearly all of its
combinational logic as net-declaration initialisers.  XiangShan's `TLBFA` kept
**19 of its 507** connects as a child of `TLB` and reported 2038 undriven nets;
every XiangShan module with undriven nets also failed its miter AND its co-sim,
and fixing this alone turned `TLB` and `PatternHistoryTable` from "differs"
into proven with 0 undriven.

`import_module` therefore recovers them: `find_elab_instance()` (over the
`elab_insts_by_def_` index) finds an elaborated instance of the same
definition, and any `cont_assign` there with `VpiNetDeclAssign()` that was not
already imported is imported too.  Pointer identity is the dedup key, which
works because NetlistElaboration pushes the definition's own cont_assigns into
the instance list by the SAME pointer -- so this is also a no-op if Surelog is
ever changed to emit them on the definition.

Do NOT "fix" this by adding the cont_assign to the definition in Surelog
without also filtering `VpiNetDeclAssign` out of
`NetlistElaboration.cpp`'s definition-copy loop: the instance would get the
initialiser twice and the net would be double-driven.


### Interface Ports: wrap them away, never skip the module

A SystemVerilog **interface port** is flattened by EVERY RTLIL frontend into one
escaped identifier per member -- `\m_axi_r_if.rready`.  Verilator cannot take
such a name as a port, so a port-by-port co-sim testbench cannot be built and
the module reports `NO_RUN (escaped port names: ...)` or, in the sweep table,
`❌ netlist unbuildable`.

**That is NOT a frontend defect.**  `read_uhdm` and `read_slang` produce the
IDENTICAL flattening (caliptra soc_ifc_top: 88 dotted ports on both sides), so
the formal miter is unaffected and sound.  It is a testbench limitation, and
the fix is to give the tools a module whose top level has no interface ports:

```systemverilog
module <M>_flat (ordinary ports, one per interface member);
  <iface> #(params) <inst> (.clk(clk), .rst_n(<dut reset>));   // iface INSIDE
  <M> dut (.<iface_port>(<inst>.<modport>), .<plain>(<plain>), ...);
  assign <inst>.<member> = <flat>;      // wrapper input  -> member
  assign <flat> = <inst>.<member>;      // member -> wrapper output
endmodule
```

Then run the co-sim with `--iface-flat`, which renames the NETLIST's dotted
ports to the same `bus_sig` spelling so both sides share a port list.

Everything the wrapper needs is discoverable, so this generalises:

* the interface ports, from the module's own declaration (`axi_if.w_sub s_axi_w_if,`)
* the interface's parameters, from `interface axi_if #(parameter integer AW = 32, ...)`
* each parameter's VALUE from the netlist: a member declared `logic [AW-1:0]
  araddr;` pins `AW` to the width of `<port>.araddr`, already elaborated by the
  importer.  Collect ALL members bound to a parameter, not the first -- a
  modport carries only some of them, so axi_if's read half pins `DW` from
  `rdata` while the write half needs `wdata`
* the interface's own `clk`/`rst_n`, matched to the DUT's ports by name and
  then by ROLE (a DUT rarely calls its reset `rst_n`; caliptra's soc_ifc_top
  calls it `cptra_rst_b`).  Prefer a real `rst`/`reset` over a `pwrgood` strap
  -- both match a reset regex, and picking the strap holds the interface in
  reset forever

Two generators exist: `test/caliptra_chip/scripts/gen_inst_wrapper.py` (used
automatically by `_iface_wrapper` in core_sweep.py for chip instances) and
`test/gen_iface_wrapper.py` (standalone, discovers everything above from the
sources, `--rtl-top` when the netlist renames the module).

**TRAP in `--iface-flat`:** rename ONLY the module's own dotted PORTS.  A
flattened hierarchy puts dotted escaped names inside a LARGER escaped
identifier --
`\$flatten\i_axi_dma.\i_aes_fifo.$0\gen_normal_fifo.under_rst` -- and a blanket
regex rewrite both renames something no port list mentions and EATS THE
TRAILING SPACE that terminates the enclosing escaped identifier, yielding
`...$0gen_normal_fifo_under_rst;`.  Verilator then reports a syntax error
hundreds of lines from the cause.

Two ways the generator silently produced NO reference at all, both fixed:

* **Interface ports declared on ONE line were not seen.**  `IFACE_PORT` is
  anchored at both ends and was matched per LINE, so
  `module FPDivSqrtUnit(FPDivSqrtUnitIF.FPDivSqrtUnit port,
  RecoveryManagerIF.FPDivSqrtUnit recovery);` written without the line break
  matched NEITHER declaration.  The generator reported "declares no interface
  ports", wrote no wrapper, and read_slang refused the bare module
  ("top-level module has unconnected interface port") -- the row read
  `⏭ no reference / skip (no run)` and nothing was ever measured.
  `iface_ports_of` now splits the header on DEPTH-0 commas.
* **No cast to an ENUM-typed member.**  The flat port is plain `logic [...]`,
  and SystemVerilog has no implicit conversion TO an enum, so
  `assign port_i.rm[g] = port__rm[...]` for
  `Rounding_Mode rm [FP_DIVSQRT_ISSUE_WIDTH]` drew
  "no implicit conversion from 'logic[2:0]' to 'Rounding_Mode'" from
  read_slang while Verilator accepted it -- a co-sim with no reference, so its
  divergences could not be adjudicated.  The unpacked-input branch now emits
  `ty'(slice)`, gated on `_is_enum_type()`: ONLY an enum needs it.  Do not cast
  more widely -- the 69 existing wrappers hold hundreds of input assigns into
  typedef'd vectors and packed structs (`PRegDataPath`, `MemAccessMode`, which
  is a struct CONTAINING an enum), all of which convert implicitly and would be
  rewritten for nothing.

Check the blast radius of a change here OFFLINE rather than by re-running the
sweeps: run the old and new `iface_ports_of` over every `work/*/*/srcs.txt` and
diff.  That found exactly 2 intended changes out of 295 modules -- plus one
apparent regression (`veer-el2 el2_dec_gpr_ctl`'s `regfile`) that turned out to
be a port inside `` `ifdef RV_LOCKSTEP_REGFILE_ENABLE ``, which the live flow
already excluded both before and after.

Two RSD rows became measurable that way, both genuine reader defects that no
sweep had ever reported: `FPDivSqrtUnit` `❌ 33 div (slang clean)` and
`MulDivUnit` `❌ 294 div (slang clean)`.  A harness fix that makes rows FAIL is
the right direction -- they were failing all along, unmeasured.

Results on caliptra instances that had never co-simulated at all:

| instance | before | after |
|---|---|---|
| `abr_inst` | NO_RUN (escaped ports) | **NO_DIVERGENCE** |
| `rvtop` | NO_RUN (escaped ports) | **NO_DIVERGENCE** |
| `soc_ifc_top1` | NO_RUN (escaped ports) | SHARED_DIVERGENCE (uhdm and slang diverge IDENTICALLY -- not a reader bug) |

Still open: an interface ARRAY port (`ahb_lite_responders[0..18]`) needs an
array instantiation in the wrapper; `ahb_lite_bus_i` remains skipped.

### Memory Inference: what makes an array a `$mem` (and what silently un-makes it)

`has_only_constant_array_accesses` (process_helper.cpp) is the gate: an array
every access of which uses a CONSTANT index becomes per-element registers, and
anything else becomes a `$mem`.  It scans **processes only** (never continuous
assignments -- see the comment there) and it must recognise both halves of the
question, or the array is misclassified in a way NO formal check will catch:

* **A byte-enabled write is a `var_select`, not a `bit_select`.**
  `Memory[addr][lo +: w] <= d` -- the shape every firtool-generated SRAM model
  uses -- arrives as ONE `var_select` (VpiName = the array, `Exprs()` =
  [address, selector]).  A scan that looks only at `bit_select` never sees the
  dynamic address and calls the array constant-indexed.  XiangShan's
  `array_8192x432` then expanded into **278558 `$eq`/`$mux` cells instead of
  one `$mem`** (`read_slang` 85 cells, `read_verilog` 33).  In a `var_select`
  only the leading ARRAY indices decide this: a `part_select` /
  `indexed_part_select` tail selects within the word and must be skipped.

* **A genvar index IS constant** and is NOT in `parameter_default_values`;
  Surelog elaborates it into a per-generate-instance `parameter` carrying the
  iteration value, reachable via `ref->Actual_group()`.  Miss that and an array
  written once per generate instance (`ibex_icache`'s `fill_data_d[fb]`, whose
  elements each have their own continuous assign) is turned into a `$mem`.

**The trap: neither direction shows up as a formal failure.**  Both netlists
compute the same function, so `equiv_induct` and the SAT miter pass either way
-- the per-element expansion is merely thousands of times bigger, and the
wrongly-inferred `$mem` diverges only in simulation (ibex_icache: `rdata_o`
wrong at cycle 164 of 200, caught by the Verilator co-sim, not by SAT).  A test
for this class must therefore assert the netlist SHAPE: drop a
`test_structural.ys` in the test directory and `run_all_tests.sh` runs it as a
gate (`select -assert-count 1 t:$mem_v2`).  See `test/mem_dyn_idx_byte_write`.


## A memwr aux wire and its priority mask are MODULE- and SYNC-scoped, not emitter-scoped

Two memory-write emitters feed the same process when one always block writes a
memory from more than one place -- verilog-ethernet's `axis_srl_register`:

```verilog
initial for (i = 0; i < 2; i = i + 1) data_reg[i] <= 0;        // emitter 1
always @(posedge clk) begin
    data_reg[0] <= s_axis;                                     // emitter 2
    for (i = 0; i < 1; i = i + 1) data_reg[i+1] <= data_reg[i];
end
```

Both are wrong in the same way: they number things from THEIR OWN counter.

* The aux wires were named `$memwr$<mem>$<i>` with `i` restarting at 0 on
  every `emit_pending_memory_writes` call, so the second call asked yosys for
  `$memwr$\data_reg$0_ADDR` again and the read ABORTED on
  `Assert count_id(wire->name) == 0 failed (rtlil.cc:2872)`.  The name now
  carries `incr_autoidx()`, the module-unique counter the Verilog frontend
  uses for the same wires.
* `MemWriteAction::priority_mask` has one bit per EARLIER action already in
  the same sync -- every memory, because proc_memwr indexes it through
  `prev_port_ids[i]` -- set where that earlier action writes the SAME memory.
  Three of the four emitters sized it by their own loop index instead, which
  is only right when they are the sole emitter in the sync.  Once the name
  clash was gone the mixed sync had masks `0'x / 1'0 / 0'x` for three actions
  and proc_memwr SEGFAULTED (exit 139).  `memwr_priority_over_prior()` sizes
  the mask from `sync->mem_write_actions` itself; the fourth emitter already
  did.

The first bug HID the second: the assert fired before proc ever ran.  A
reader crash fixed in one place is worth re-running to the end before calling
the row fixed.  test/memwr_two_writes_one_block carries the shape; it is
formally equivalent to read_verilog with the fix and aborts without it.

## Memory write PORTS are numbered by walking a dict, and yosys dicts run BACKWARDS

`proc_memwr` numbers a memory's write ports by walking `module->processes` --
and yosys's `dict` iterates in REVERSE insertion order (hashlib.h: `begin()` is
the LAST entry and `operator++` DECREMENTS it).  So a memory written from more
than one always block gets its write ports numbered backwards, and that is not
cosmetic: `write_verilog` emits one `always` block per write port IN PORT ORDER,
so the LAST port is the one that takes a same-address collision.

RSD's `RegisterMultiPortRAM` / `BlockMultiPortRAM` / `BlockTrueDualPortRAM`
write their array from a generate-for over the write ports, which is one
SEPARATE always_ff per port:

```systemverilog
for (genvar i = 0; i < WRITE_NUM; i++)
    always_ff @(posedge clk)
        if (we[i]) array[ wa[i] ] <= wv[i];
```

so genvar 0 won every collision in our netlist where the RTL simulator and
`read_slang` let genvar WRITE_NUM-1 win -- 54 co-simulated cycles on
BlockMultiPortRAM, 15 on RegisterMultiPortRAM, 2 on BlockTrueDualPortRAM.
`read_slang` is immune because it emits `$memwr_v2` CELLS itself with explicit
PORTIDs and never consults the dict; `read_verilog` has the same shape we did
and is backwards in the same way.

Separate always_ff blocks are a race in the LANGUAGE but not in a SIMULATOR:
the blocks are evaluated in source order, so the last one in the source takes
the location.  `merge_memwr_syncs()` (a module-level post-pass next to
`finalize_dead_selfhold_defaults()`) therefore gathers, per (clock edge, clock
signal), the memory-write actions of every sync that writes a memory another
sync writes too, and puts them in ONE sync in SOURCE order -- recovered by
sorting the processes on `name.ref().untag().raw()` (TwinePool interning order == creation
order), the one thing dict iteration does not give.  Only the actions move;
each donor process keeps its root_case, which drives that port's addr/data/en
wires.  Priority masks are reindexed so each action keeps exactly the priority
it had over its OWN original sync's actions and takes none over the others --
`0'x / 1'0 / 2'00 / 3'000`, bit-identical to read_slang.

Two guards that matter: a process with an async-reset (ST0/ST1) sync is left
alone, because `proc_memwr` builds the write enable by scanning the OWNING
process for those syncs and moving the action elsewhere would drop the gating;
and a donor moves ALL of its actions or none, because a priority mask is
indexed by position within its own sync.

**No formal check can see this.**  The blocks compute the same function and
have no priority between them, so the miter is satisfied by any numbering and
the sweep row read `✅ equivalent` beside its co-sim divergences for weeks (and
was written off here as "racy RTL, not a reader defect").  A test for this class
must assert the PORT ORDER: see `test/memwr_multi_block_port_order`, whose
`test_structural.ys` pins port i to the i-th always_ff by intersecting each
`$memwr_v2`'s ADDR cone with that block's address input.

## A MODULE-LEVEL loop variable keeps its `loop_values` entry after its loop

The comb for-loop unroller publishes the loop variable's post-loop value into
`loop_values` so a later statement can read it -- `for (j=1;j<=i;j++) ...;
x = S[j-1]` must see `j == i+1`, which is what the LRM says (the init runs,
then the condition fails).  But it only publishes when the variable does not
ALREADY have an entry, because an inlined function's own `for (int i)` must not
leak its exit value over the enclosing process loop's `i` (RSD
DCacheMissHandler's MergeStoreDataToLine, whose leak selected element 8 of a
2-entry array and stopped the MSHR allocating).

A MODULE-LEVEL loop variable breaks that test, because its entry SURVIVES its
own loop.  cvw's carry-less multiplier (`src/ieu/bmu/clmul.sv`) is

```systemverilog
integer i, j;
always_comb
  for (i=0;i<WIDTH;i++) begin : outer
    S[WIDTH*i] = X[0] & Y[i];
    for (j=1;j<=i;j++) begin : inner
      S[WIDTH*i+j] = (X[j] & Y[i-j]) ^ S[WIDTH*i+j-1];
    end
    ClmulResult[i] = S[WIDTH*i+j-1];     // j's post-loop value, i+1
  end
```

and from outer iteration 1 on, the `loop_values["j"] = 1` left behind by
iteration 0's inner loop made that loop look NESTED inside an enclosing loop
over `j`, so its post-loop value was RESTORED to 1.  Every `ClmulResult[i]`
then read `S[WIDTH*i]`, the FIRST partial product: 620 diverging co-simulated
cycles across `clmul` (300), `zbc` (300), `bitmanipalu` (12) and `alu` (8) --
one multiplier seen through three enclosing modules.

`unrolling_loop_vars_` is the stack of variables whose comb for-loops are
MID-UNROLL (pushed and popped by an RAII guard, so every exit path of the
`vpiFor` case is covered), and the restore now also requires the variable to be
on it.  A genuine shadowing nest still restores; a sibling's leftover does not.

Two traps when working on this:

* **Rewriting the index proves where the bug is.**  Replacing only the read
  with the arithmetically identical `S[WIDTH*i+i]` made read_uhdm match
  read_slang on every vector, which localised the defect to the `j` FOLD -- the
  unroll log already printed the right `final=` values and `assign \j <i+1>`
  was emitted.  Do not sed the pattern blindly: `S[WIDTH*i+j-1]` also appears
  on the RHS of the inner loop, and replacing both breaks the accumulation and
  makes read_slang fail too.
* **The miter column moves for an unrelated reason.**  `zbc` / `bitmanipalu` /
  `alu` went from `❌ differs` to `❓ SAT timeout`: with the counterexample gone
  the solver runs to its budget on a 64-bit clmul (alu's miter 29s -> 328s).
  That is not a regression -- `clmul` itself became `✅ equivalent` -- but it
  can only be told apart by measuring the CONTROL.

A test for this class must assert the VALUE (it is wrong arithmetic, not a
wrong shape): `test/loopvar_postloop_sibling` proves three carry-less products
with `sat -verify -prove`.

## An inlined body's FORMAL must never resolve to a same-named MODULE WIRE

A task / `void function` called as a STATEMENT from an `if` / `case` arm
(`case (sel) 1'b1: EmitOps(ops, src);`) has its output argument staged in a
temp -- `$0\<fn>$func$<file>:<line>$<id>.ops` -- and the arm copies that temp
back to the real signal.  Any resolver that finds the BASE of a write by name
must therefore prefer the formal's temp over a module wire of the same name, or
the body writes the module wire while the arm's copy-back selects a temp
nothing ever wrote:

```
assign \ops [8] 1'1                                      <- body, real wire
switch \sel
  case 1'1: assign \ops $0\EmitOps$func$dut.sv:24$2.ops[17:0]$3   <- no driver
```

`import_hier_path`'s elem-array struct-field branch resolved its base with
`find_wire_in_scope(base)` and did exactly that (`ops[0].valid = 1'b1` on an
`output op_t [1:0] ops` formal).  The mapping lives in TWO places and both have
to be consulted: `input_mapping` (the `task_mapping` a straight-line body
statement passes down) and `current_comb_values` (where `TaskMapBridge` puts it
for an `if` / `case` INSIDE the body).  Guard on the mapped value being a wire
whose name carries `$func$`, so a module signal is never displaced.

**Re-measure before implementing a recorded plan.**  The expected-fail entry
for this prescribed a 473-line refactor of `inline_task_body_comb` to carry a
`CaseRule` target, from a time when `ops` had NO driver at all and three
attempts had failed (each passing the unit test and then breaking RSD's
`Decoder`, once to 3859 never-assigned bits).  By the time it was fixed the
netlist had changed: `ops` was driven, the bodies at root level were harmless
(two independent temps, one selected per arm -- the correct lowering for a pure
function), and one guarded lookup was the whole fix.  `Decoder` and
`PreDecodeStage` measured BYTE-IDENTICAL against a control with only
`expression.cpp` reverted, which is the only way to know that trap was avoided
rather than merely unobserved.

## A CONCATENATION target over an inlined function's LOCALS is written in three places

```systemverilog
{int_result, lower_bits} = {1'b1, mant, 31'h0} >> shift_amount;
lsb = int_result[0];
...
if (expo <= 157) int_result = int_result + {31'h0, round_up};
```

RSD's `FP32CVT_F2I` (FloatingPointUnit/FP32PipelinedOther.sv) needed THREE
fixes for this one statement, each of which hid the next:

* **The LHS.**  `tf_local_lhs` knew `vpiRefObj` / `vpiBitSelect` /
  `vpiHierPath` and not a concatenation, so each element fell through to
  `import_ref_obj`'s unknown-signal path, which FABRICATED a 1-bit module wire
  (`wire \int_result`) -- the RHS was truncated to those bits and the real SSA
  temps were never written.  Its concat branch is ALL OR NOTHING: a partially
  mapped concat would write the right bits to the wrong place.  Operands are
  MSB-first and `SigSpec::append` adds at the MSB end, so walk them backwards.
* **The arm merge.**  `thread_comb_if` scans a branch's actions through
  `comb_blocking_base`, which names only a SINGLE-WIRE target, so a concat
  action was invisible to it and the arm kept the local's X-at-call-entry
  value.  A multi-chunk action is now split per chunk and keyed the way
  `emit_comb_assign` records `current_comb_values` (whole wire name, only a
  leading backslash stripped) -- NOT the way `comb_blocking_base` spells it:
  the other arm's plain write reaches the merge through the ccv snapshot diff
  under that spelling, and the two arms have to meet on ONE key.
* **The in-flight value.**  Every write to an inlined local must be threaded
  under its `$0\<fn>$func$<file>:<line>$<id>.<name>` temp name, because that is
  the key `mapped_inflight()` consults on a later read or select.  Only the
  single-wire and single-chunk shapes were; `record_concat_tf_local_inflight()`
  now covers a concatenation, called from `inline_task_body_comb` (an
  unconditional write) and `process_stmt_to_case` (a write inside an arm).
  Without it `lsb = int_result[0]` took bit 0 of the RAW TEMP WIRE, whose final
  value already includes the LATER `int_result = int_result + round_up`, so
  `round_up` fed back into itself: one combinational loop at
  FP32PipelinedOther.sv:108 and a netlist `eval` could not evaluate at all.

**Finding it needed the harness stimulus, not random vectors.**  400 random
`eval` vectors found nothing: the arm needs `fpuCode` in
`{FC_FCVT_WS, FC_FCVT_WUS}` (2 of 32) AND `127 < expo <= 157` (31 of 256),
about 0.8% per vector.  `test/netlist_cosim.py`'s testbench is a deterministic
64-bit xorshift (`x^=x<<13; x^=x>>7; x^=x<<17`) shifted into a 4096-bit
register, 4 draws per cycle, so replaying it in Python gives the exact inputs
of any cycle -- and for a PIPELINE_DEPTH=5 module the output at cycle N comes
from the stimulus of cycle N-3.  One `eval` on that vector showed `32'x`
against read_slang's `ff1ff94d`.

**Neither half is gateable by a miter**: it cannot tell X from a value, and a
combinational loop makes the netlist unevaluatable rather than wrong.
`test/func_concat_lhs_local` therefore asserts `check -assert` for the loop,
`sat -verify -prove result <value>` for the value, and
`select -assert-count 0 w:int_result` for the fabricated wires.

## An interface's OWN PORT as an instance actual: the MODPORT is what disambiguates

`.clk(port.clk)` where `clk` comes from
`interface MulDivUnitIF(input logic clk, rst);` -- an interface's own PORT, not
a member declared in its body -- reaches `import_instance` in the ELABORATED
view as a BARE NET named `clk`, with the USE site's location and no interface
port anywhere in its name.  `resolve_bare_iface_member_actual()`
(interface.cpp) matches such an actual back to one of the module's interface
ports by TYPE: every interface definition that declares a member of that name
is a candidate type, and the module's UNIQUE port of such a type pins the wire
`\<ifport>.<member>`.

That type test alone is ambiguous for `clk` and `rst`, because a codebase that
writes `interface FooIF(input logic clk, rst);` declares them in EVERY
interface.  RSD's `MulDivUnit(MulDivUnitIF.MulDivUnit port,
RecoveryManagerIF.MulDivUnit recovery)` therefore had two candidates for `clk`
(`ncand=2`) and the resolution gave up -- so BOTH its multiplier and its
divider instances lost `.clk(port.clk)` entirely:

    Warning: Logic_net 'clk' not found as wire in module (generate scope: BlockMulUnit[0])
    Warning: Port clk has empty connection
    Warning: Wire ...BlockMulUnit[0].mulUnit.clk is used but has no driver.

With no clock the pipeline registers never advanced and `port.mulDataOut` sat
at 0 from cycle 7 on -- 294 diverging co-simulated cycles on `MulDivUnit` and
33 on `FPDivSqrtUnit`, both `slang clean`.

**The missing test is the MODPORT** (LRM 25.5): a member is reachable through a
port only if the modport BOUND to that port exposes it.
`RecoveryManagerIF`'s `MulDivUnit` modport lists only `toRecoveryPhase` /
`flushRange*` / `flushAllInsns`, so it is not a candidate for `clk` at all and
`port` wins uniquely.  The candidate loop now checks the bound `modport`'s
`Io_decls()`; a whole-interface port (no modport) still exposes everything.
This only ever NARROWS the candidate set, so a port that already resolved
uniquely cannot break -- it must expose the member or the source would not
compile.

Three things not to repeat here:

* **The actual is a BARE NET, not the hier_path you see in the dump.**  The
  DEFINITION view shows `vpiHighConn: \_hier_path: (port.clk)`, which invites a
  fix in `import_hier_path` or a hier_path branch at the connection site.  Both
  were written and thrown away: the elaborated high_conn is `VpiType=36`
  (vpiNet), so the hier_path branch never fires, and a late catch-all in
  `import_hier_path` changed `connect \clk` counts ELSEWHERE without fixing
  the target.  Probe the high_conn's type before choosing a site.
* **`\<ifport>` has a placeholder wire** at import time carrying only `\src`,
  removed later -- so neither "the base has no wire" nor an `interface_port`
  attribute can be used to recognise an interface base.
* **Five synthetic repros failed** (own port as an actual; + a generate loop;
  + a paramod child; + a parent `always_ff @(posedge port.clk)`; + a `_flat`
  wrapper top).  What they all missed was a SECOND interface port whose type
  also declares `clk`.  The probe that cracked it printed `ncand` from the
  resolver on the real module.

A test must assert the CONNECTION, not a value: a dropped port connection still
builds a netlist, the register merely never clocks.  See
`test/iface_own_port_modport_clk`, whose
`select -assert-count 1 t:child %ci:+[clk] w:port.clk %i` finds the cell alone
without the fix.

## A $unit enum constant is a FABRICATED NET outside its declaring file

`typedef enum logic[1:0] {SCR1_MEM_WIDTH_BYTE, SCR1_MEM_WIDTH_HWORD,
SCR1_MEM_WIDTH_WORD} type_scr1_mem_width_e;` at FILE scope in a shared `.svh`
is a **$unit** (compilation-unit) typedef: the include guard means exactly one
file actually declares it, and the compilation unit is shared, so the LRM makes
the name visible in every other file.  Surelog resolves a reference to such an
enum constant ONLY inside the declaring file.  Everywhere else the name does
not resolve, Surelog FABRICATES a 1-bit implicit `logic_net` with that name on
the module, and binds the `ref_obj`'s `Actual_group()` to it -- so the
reference reads ONE UNDRIVEN BIT instead of the constant's value.

That was the whole of `scr1_pipe_exu`'s 281-cycle co-sim divergence.  The top
module read fine (it IS the declaring file), but its child `scr1_pipe_lsu`
collected 35 such nets: `lsu2dmem_width_o` became a 1-bit `$mux` between
undriven bits instead of `2'b10`, so the dmem width / command and the whole
exception-code path went X.

`import_module` drops them before `import_net`: `is_unit_enum_const_net()`
matches a `logic_net` with NO typespec of its own whose name is an unambiguous
enum constant collected from `design->Typespecs()` (the $unit scope), and
`import_ref_obj` then falls through to the design-wide enum-constant map.  The
typespec guard is what keeps a genuine declaration safe; a $unit name is
visible in every file, so it can never legally also be a net.

**Nothing structural flags this class.**  The sweep's row stayed
`✅ 0 undriven` and the formal column is a SAT timeout on that module, so the
only thing that caught it was the Verilator co-sim.  A test for it must assert
the netlist CONSTANT -- `select -assert-count 0 w:<ENUM_PREFIX>*` -- or compare
against `read_verilog`, which resolves $unit typedefs across files correctly.
See `test/unit_enum_const_child_ref` (two files, typedef in the first, the
reference in the second; both its `test_structural.ys` and its formal check
fail without the fix).

## A type-parameter typespec is a CLONE with unbound parameters

Surelog does not hand a `parameter type` binding over by reference: it COPIES
the typedef into the receiving instance.  The copy keeps the source location
but loses every parameter binding, and the receiving module has no parameter of
that name, so a member declared over one measures nothing:

```systemverilog
module mid #(parameter int ADDR_WIDTH = 0, ID_WIDTH = 0);
  typedef struct packed { logic [ADDR_WIDTH-1:0] addr;
                          logic [ID_WIDTH-1:0]   id; } aw_t;
  inner #(.aw_t(aw_t)) u_i (...);      // mid instantiated with 32 / 4
```

Inside `u_i` the clone carries `ref_obj (work@dut.u_m.u_i.aw_t.aw_t.addr.ADDR_WIDTH)`
with **no `vpiActual`**.  `ADDR_WIDTH` resolves to nothing, `[ADDR_WIDTH-1:0]`
becomes the degenerate `[-1:0]` (two bits, per the LRM's `|msb-lsb|+1`), and
`aw_t` measures 4 bits instead of 36.  Relayed one level further
(`leaf #(.d_t(aw_t))`) the clone arrives with **no `VpiParent` at all** and its
names stripped to `aw_t.addr.ADDR_WIDTH`.

Two consequences worth remembering:

* **`get_width_from_typespec(ts, inst)` does not measure against `inst`.**  The
  range bounds go through `import_expression`, which resolves names against the
  importer's `current_scope ? current_scope : current_instance` — the `inst`
  argument only steers `resolve_type_param_typespec`.  The same typespec
  therefore measured 2 bits or 32 depending on which module was being imported
  at the time.  To measure a typespec in a chosen scope you must MOVE
  `current_instance` (see `declaring_instance_of_cloned_typespec` in
  `module.cpp`), not just pass a different `inst`.
* **The declaring scope is findable.**  Walk the instance ancestors of the
  clone's `type_parameter` until one lists a typedef with the same name and
  source location; for a detached clone, look the location up in
  `elab_typedef_owners_` (built alongside the elaborated-instance index) and
  prefer a candidate on the path above `current_instance`.

Symptom in the wild: PULP `axi_cut`'s `output axi_req_t mst_req_o` with
`.data_o(mst_req_o.aw)` measured 41 bits instead of 72, the narrow-output
widening connected only those bits back, and `axi_cut_intf` reported 125
undriven nets against `read_slang`'s 2.  Test:
`test/typeparam_struct_member_width`.


## Throwaway modules: delete the caches with the module

`import_module_hierarchy` folds a parameter RHS in an ISOLATED module so the
paramod signature carries the value the instance really has, then deletes it:

```cpp
RTLIL::Module* saved = this->module;
this->module = design->addModule(NEW_ID);
RTLIL::SigSpec v = import_expression(param_assign->Rhs());
discard_eval_module(this->module);        // NOT design->remove()
this->module = saved;
```

The trap is that `import_expression` CACHES what it creates.  `import_ref_obj`'s
unknown-signal fallback fabricates a 1-bit wire for a name it cannot resolve --
a TYPE name reads exactly like a signal reference -- and the second reference in
the same expression then finds it with `module->wire()` and records
`name_map[name]`.  Plain `design->remove()` frees the wire and leaves the cache
pointing at it, so the next reference to that name returns the dangling `Wire*`
and `RTLIL::SigSpec(wire)` reads a garbage width out of freed memory.

`discard_eval_module()` therefore collects the module's wires FIRST (afterwards
there is nothing left to compare against) and drops every cache entry naming
one, before removing the module.  Use it at every isolated-fold site.

**This class of bug cannot be gated on the netlist.**  Whether it corrupts
anything depends on what the freed block happens to hold: PULP's
`axi_burst_counters` (common_cells `cc_id_queue`, whose `localparam type id_t =
logic[IdWidth-1:0]` arrives as a reference to an unknown signal) aborted with
`Assert 'chunk_.width >= 0' failed` under `yosys check.ys`, passed under
`yosys -s check.ys`, and never reproduced under gdb -- which is what made an
earlier session write it off as "-q-dependent, no minimal repro".

Valgrind is the deterministic oracle, so a test for this class ships a
`test_memcheck.ys` next to its `dut.sv`; `run_all_tests.sh` reads it under
valgrind and fails on any `Invalid read`/`Invalid write` (skipped where
valgrind is not installed).  See `test/eval_module_stale_wire`.


## Code Style

- Use RTLIL types consistently (`RTLIL::SigSpec`, `RTLIL::Wire`, etc.)
- Check `mode_debug` before logging
- Always escape identifiers with `RTLIL::escape_id()`
- Handle both `Actual()` and `Actual_group()` for references

## Testing Workflow

1. **Create test**: Add `dut.sv` in `test/<test_name>/`
2. **Generate UHDM**: Surelog automatically runs via workflow script
3. **Compare paths**: Script runs both UHDM and Verilog frontends
4. **Check equivalence**: Formal verification with Yosys SAT solver
5. **Debug differences**: Use diff tools on IL files and debug mode
## A struct array with an ENUM member is an `array_var`, an all-logic one an `array_net`

Surelog keys the representation of `predec_t predec_mod [N];` on the element
type: all-logic members -> `array_net` whose inner `struct_net` carries the
struct typespec; any ENUM member -> `array_var` over a `struct_var`, whose
OWN typespec is a bare `array_typespec`.  A handler that discovers the element
struct only through `Nets()` / `Array_nets()` / the variable's own typespec
silently declines the array_var shape -- `emit_dynamic_array_elem_field_write`
did, and `arr[cycle].field = rhs` fell through to import_hier_path's READ path
whose LHS is the element's IN-FLIGHT value (after `arr[cycle] = src[cycle % 3]`
that is the SOURCE element; OTBN otbn_mac_bignum_fsm, 18 driver conflicts).
Take it from `array_var->Variables()[0]->Typespec()` as well.

Two traps for a test of this class: the same shape without the enum member
reads clean (three minimal repros missed it), and the SAT miter is VACUOUS on
a doubly-driven wire -- gate on `proc; opt_clean; check -assert`
(test/array_var_elem_copy_field_write/test_structural.ys).

## Surelog `-synth` is on in every flow

`read_sv` and every script that writes a `.uhdm` for `read_uhdm`
(test_uhdm_workflow.sh, run_all_tests.sh, the frontend matrix, sv_tests_sweep,
ext_flow, the VHDL runner, the caliptra chip flow) pass Surelog `-synth`: UHDM's SynthSubset drops file I/O and randomisation calls,
classes, fork / wait / events, VHDL `wait for`, `now`, time / real / file /
access objects and shared variables, and KEEPS `$display`, the severity tasks
and assertions (they become `$print` / `$check`).  `read_sv -nosynth` and
`SURELOG_SYNTH_FLAG=` (empty) turn it off -- use the latter for an A/B.

**The CVA6 equivalence flow is the exception** (cva6_equiv/run_cva6_equiv.sh
passes neither `-synth` nor `-filterprotected`).  `tc_sram_wrapper` holds its
whole SRAM model inside `translate_off`; stripped, the wrapper is ports only,
read_uhdm marks it `(* blackbox *)` (read_verilog's rule), and every cache
miter (`wt_dcache`, `std_nbdcache`, `cva6_icache`, ... 7 modules) dies on "No
SAT model available for cell ...i_tc_sram_wrapper".  The suite's expectations
were all recorded on the full RTL, SRAM model included.

`-synth` also strips `translate_off` regions, which `ext_flow` never did
before (no `-filterprotected`): its netlists changed only by that -- verilog-ethernet's `lfsr` defines `SIMULATION` under
`translate_off` and now takes its `"LOOP"` style, axi / apb lose their
elaboration-time `$fatal` parameter checks.  Measured on 2026-12-13: the VHDL
corpus gained 172 passing cases; the regression lost only
`vhdl_protected_type`, a SynthSubset bug (it drops a NON-shared protected-type
variable), fixed in UHDM #1268 (Surelog a7f7ed7f) together with selects of
a dropped access object (`a(b)` kept its statement: 3 corpus cases).  The
same fix put two cases back on expected.txt that `-synth` had made pass by
dropping the very state the reader refuses (GhdlSynth crc_entity_draft,
NvcRegress protected6): a pass that comes from dropping is not a pass.


Surelog (since the VHDL-2019 builder, Surelog #4393-#4402) parses `.vhd` /
`.vhdl` sources and lowers them into the same UHDM model as SystemVerilog:
an entity + architecture is a `module_inst` (with `vpiArchitectureName`), a
generic is a `parameter`, a package constant a package `parameter`, and a
process an `always`.  Two VHDL shapes need the reader's help:

* **A clocked process keeps VHDL's shape.**  `process(clk) ... if
  rising_edge(clk) then` arrives as `always @(clk) if (rising_edge(clk)) S`
  -- a LEVEL-sensitive event list and the edge as a call no function
  defines -- so it scored combinational and the flop vanished.
  `lower_vhdl_edge_process()` (process.cpp, called first thing in
  `import_always`) rewrites it to `always @(posedge clk) S`, and the
  async-reset form `if rst = '1' then A elsif rising_edge(clk) then B` to
  `always @(posedge clk or posedge rst) if (rst == '1') A else B` (`'0'` ->
  negedge).  VHDL-2008's bare `if rst then` (`if not rstn then`, `?? rst`)
  arrives as the bare signal: posedge, each `not` flipping it
  (test/vhdl_bare_reset).  The wait form `process begin wait until
  rising_edge(clk); S end process` arrives with NO event control (an
  `always` whose block starts with a `wait_stmt`); when that wait is the
  first statement and the only wait, it is `always @(posedge clk) S`, an
  edge ANDed with a condition runs S under `if`, and `wait until clk =
  '1'` is a rising edge -- VHDL only, SystemVerilog's `wait (c)` is a
  level wait (#2020, test/vhdl_wait_until_edge; GHDL's synthesis infers a
  LATCH for `wait until clk = '1'`, so test/vhdl_wait_until_level is
  structural).  Anything else is left alone.
* **A conversion to an UNCONSTRAINED array type** (`std_logic_vector(x)`,
  `unsigned(x)`) is a `vpiCastOp` whose `logic_typespec` is a vector with no
  range; it keeps the operand's width.  Measuring the rangeless type gave ONE
  bit and truncated the value.  Inside another call's arguments
  (`resize(signed(a), 12)`) Surelog hands the same conversion over as an
  undefined CALL named `signed` / `unsigned` / `std_logic_vector`: a
  pass-through too.
* **The IEEE packages are bound, not inlined.**  Surelog restores
  `std_logic_1164`, `numeric_std` & co. from its precompiled cache
  (`bin/pkg/ieee/ieee.uhdm`, built by `PrecompileIEEE` next to the surelog
  binary; `-noprecompiledcache` turns it off) and BINDS calls to their real
  bodies.  The reader does not inline those bodies (std_ulogic lookup tables,
  attributes, unconstrained locals): `is_ieee_subprogram()` (uhdm2rtlil.h,
  a `task_func` whose full name starts with `ieee@`) keeps the by-name paths
  alive for a bound call exactly as for an unbound one -- `rising_edge` /
  `falling_edge` in `lower_vhdl_edge_process()`, and `to_integer`,
  `to_unsigned`, `to_signed` and `resize` in expression.cpp as width / sign
  conversions (a narrowing `resize` of a SIGNED keeps the sign bit, as
  numeric_std specifies).  Without it `arr(to_integer(unsigned(i)))` read
  element 0 for every `i`, and with the cache the read aborted inside
  `to_x01`.  A user-defined function of the same name still uses its own body.
* **A range-choice aggregate is an index-keyed pattern.**
  `(7 downto 4 => '1', others => '0')` arrives as `'{7: .., 6: .., 5: ..,
  4: .., default: ..}` on a packed vector.  The keyed-pattern branch knew
  only unpacked arrays and the vector read the keyed values in LIST order;
  it now keys the vector's own range, taking a constant's type from its
  `param_assign`.  (The same pattern in SystemVerilog with a NON-constant
  value is folded to 0 by Surelog itself -- a Surelog bug, not ours.)

* **The HEAD of a VHDL path carries a full name.**  `q.keep(0)` is
  `hier_path[ref_obj q, bit_select keep]`, the SystemVerilog shape (Surelog
  #4453), but its head has `VpiFullName` `work@top.q` where a SystemVerilog
  head has none (`ref_obj::VpiFullName()` is recomputed from the actual, so
  Surelog cannot clear it).  `import_hier_path`'s resolve-by-own-full-name
  fallback returned the head's wire with elements still to go: every write to
  a bit of a field drove the whole record.  It is skipped for the head of a
  longer path (#1976, test/vhdl_record_field_bit -- gated on `check -assert`,
  a doubly-driven wire being invisible to a miter).

* **A slice with VARIABLE bounds** (`w(sd*8 + 7 downto sd*8)`) is legal
  VHDL but never SystemVerilog, where a non-constant select must be `+:`.
  import_part_select folds bounds under force_const_fold, which read `sd`
  as 0 and returned `w(7 downto 0)` for every `sd`.  When the two bounds
  are the same expression a constant apart (`split_const_addend` +
  `same_uhdm_expr`) the slice is a `$shiftx` window of that width
  (test/vhdl_variable_slice, GhdlSynth memdp01/memmux04).
* **The VHDL-only operators** (uhdm_vpi_user.h 6200-6214: `mod`, `rol` /
  `ror`, `sla` / `sra`, `nand` / `nor`, `abs`, `??`, `?=` `?/=` `?<` `?<=`
  `?>` `?>=`) fell to import_operation's default and imported as EMPTY
  values -- 194 sweep cases "passed" with a constant where the operator
  was.  `mod` is `$modfloor` (the sign of the divisor; `rem` is
  vpiModOp).  GHDL's SYNTHESIS of `mod` is wrong for many negative
  operands and rejects a variable `sla` / `sra`, so those are proved
  against `ghdl -r` values (test/vhdl_mod_shift_rotate); the rest against
  GHDL's synthesis (test/vhdl_only_ops).

* **A selection of a VALUE** (`invert(i)(3 downto 0)`, `to_unsigned(n,
  32)(31 downto 16)`; Surelog #4492) is a hier_path headed by the call
  (func_call, method_func_call, attribute_name, cast) whose selects, with
  no name of their own, index the call's RESULT in the result's own range.
  `import_value_selection()` takes that range from the head's type when it
  is constrained, else (W-1 downto 0) for a descending select and (1 to W)
  for a string; Surelog #4500 puts the result's actual bounds on the head
  when it knows them (test/vhdl_value_selection).

* **An alias of a formal** (`alias av : std_logic_vector(v'length - 1
  downto 0) is v;`) is a function-local `parameter` whose param_assign RHS
  names the io_decl: the inliner maps it to the formal's bits under the
  alias's own range (GhdlSynth loop01).  `FuncParamBind` must skip such a
  value -- read outside a call it fabricated a 1-bit module wire `v`.
  VHDL's `next when c` / `exit when c` carry `c` on the `continue_stmt` /
  `break_stmt` (`Condition()`); every handler honours it (it was ignored,
  and `next when` skipped every iteration's tail: loop05).
* **IEEE conversions are pass-throughs**: `To_01`, `To_StdULogicVector`,
  `To_bitvector`, float/fixed_pkg `to_sulv` / `to_slv`, ... copy the bits
  of a two-state value; their inlined element-wise bodies returned 0.
  test/vhdl_alias_next_when.
* **VHDL libraries** (Surelog #4525): an entity analyzed into a library
  other than `work` (`-map libs.map`, `--work=<lib>`) is the definition
  `<lib>@<entity>`; `work@<entity>` is unchanged.  The reader strips only
  `work@`, so such an entity is the RTLIL module `\<lib>@<entity>` and two
  same-named entities in two libraries stay two modules.  That spelling is
  deliberate: a `.` would read as hierarchy, and the definition's own
  objects are `<lib>@<entity>.<name>`, the same shape as `work@...`.
  test/vhdl_two_libraries (GhdlSynth issue3094 is the upstream case).

* **VHDL `report` is not imported** (Surelog #4526 lowers it to $display /
  $warning / $error / $fatal): its message builds strings -- user functions
  over package constants, OSVVM's protected types -- that failed whole
  reads when inlined only to be printed (NvcRegress bounds45), and GHDL's
  synthesis drops it too.  Concurrent and sequential ASSERTS stay imported
  as $check: they are the design's properties.  A `%t` whose argument is
  not $time / $realtime (a VHDL time value) prints as `%d`.

* **The Synopsys packages are bound into ieee too** (Surelog #4527):
  `std_logic_arith`, `std_logic_unsigned`, `std_logic_signed`,
  `std_logic_misc`.  Their operators arrive as plain operations; their
  FUNCTIONS are by-name conversions in expression.cpp, like numeric_std's.
  `conv_integer` / `conv_unsigned` / `conv_signed` /
  `conv_std_logic_vector` extend by the TYPE of the bound overload's first
  formal (SIGNED and INTEGER sign-extend; a std_logic_vector operand is
  signed only in std_logic_signed) -- never by the function name.  `ext`
  zero-extends, `sxt` sign-extends, and `*_reduce` are `$reduce_*`
  (test/vhdl_synopsys_conv, proved against `ghdl --synth -fsynopsys`).
* **A function returning an unconstrained `string`** measures one bit by its
  type.  When every `return` in its body is a string literal of ONE length,
  that length is its width (`vhdl_unconstrained_return_width`, used by
  both the inliner and the compile-time evaluator), so `g(n)(1 to 2)`
  selects in range (test/vhdl_string_value_select, GhdlSynth paren9).
* **A reference bound to a declared net or variable is that object**, even
  when a package declares a constant of the same name: import_ref_obj's
  bare-name package-parameter lookup is skipped for it (a net Surelog
  FABRICATED for an unresolved name has no typespec and still falls
  through).  `signal sel : st` beside `constant sel : st := a2` in a package
  read a2 (test/vhdl_pkg_const_shadow, GhdlVests ch_08_fg_08_02).

**The oracle is GHDL.**  read_verilog, read_slang and Verilator cannot read
VHDL, so a VHDL test names its reference in project.f:
`# ghdl: <module> <ghdl --synth args>` lines make `test/ghdl_ref.sh` (run by
the workflow) write `ghdl_ref.v`, GHDL's own synthesis as plain Verilog, one
renamed module per line (one per generic set).  `test_structural.ys` proves
the read_uhdm netlist against it with `equiv_make` / `equiv_induct` (a
`-tempinduct` miter does not converge: it cannot pair GHDL's register names
with ours), and `# simref: <files> <top>` makes the Verilator co-sim
simulate that reference as the RTL side.  A mixed test keeps its SV top and
swaps only the entity (test/vhdl_mixed/vreg_shim.sv).  CI installs `ghdl`
(ubuntu-24.04: 4.1, which has `--synth --out=verilog`); locally
`ghdl_ref.sh` also finds /usr/local/bin/HDL_simulator/GHDL/bin/ghdl.
The equivalence matches on PORTS only (`rename -hide` of every other
name): GHDL packs an internal record's fields in its own order.

**A VHDL or mixed test must be a real synthesis test**: inputs and outputs,
every output bit depending on an input, every input bit reaching an
output.  A tautology (`u <= x xor x`), a bit ANDed with a constant '0', a
zero-extension or an unused slice passes every miter while proving
nothing about those bits.  `test/co_audit.py test/<name>` reads the
design, flattens it and reports constant outputs (structurally and by SAT
over 20 cycles), outputs with no input in their cone and inputs that reach
no output; it exits non-zero on any of them.  Run it on every new test.

**GHDL's synthesis is not infallible -- its simulator is the arbiter.**
`ghdl --synth` (5.0-dev) TRUNCATES a narrowing `resize(signed(x), n)`,
while numeric_std and `ghdl -r` keep the sign bit (x"88" to 5 bits:
synth 01000, simulation and read_uhdm 11000).  When read_uhdm and the
GHDL netlist disagree, run the expression in a small VHDL testbench under
`ghdl -a/-e/-r` with `report to_string(...)` before calling it a reader
bug.
Tests: test/vhdl_counter, test/vhdl_mixed.

**Surelog's own VHDL tests run through the reader from test/VHDL**, with no
source copied: `test/VHDL/run_vhdl_tests.py` finds every VHDL test of the
Surelog submodule through its `.sl` command file (one case per line of a
`-batch` test: GhdlGna, GhdlSynth, GhdlVests, NvcRegress, NvcUnit, ... --
14,787 cases, 3,300 of them `*Cob` variants whose top-level signals are
ports), runs Surelog and then `read_uhdm; proc; check`.  A case Surelog
rejects never reaches the reader and is only counted (1,097); a case that
reaches it and fails is listed in `test/VHDL/expected.txt`, a ratchet in both
directions like the other lists (143 at Surelog e552a1f2 after the edge
cofactoring and the per-bit override, with Surelog `-synth`; 28 are `unsupported VHDL
clocked-process shape`, then 20 protected-type / outer-state refusals of
#2044 below -- `-synth` drops most testbench-only shared state before
the reader sees it).  An unsupported clocked-process shape is a clocked process
neither the shapes nor the edge cofactoring lowers.  `ghdl --synth` rejects
most of the 28 too; it ACCEPTS issue3166 board and issue563 counter but
drops one of their two clocks, so a GHDL accept is not a reason to lower.
The real gaps are an edge in a function whose clock is a record field
(issue2177) and a procedure with arguments (subprg02), #2027.  Lowered since: `q <= d when rising_edge(clk) [else q |
else unaffected]`, an edge `if` followed by statements that write other
objects (split into a clocked and a comb process), variable temporaries
before the edge `if`, an `else` that only holds, several set / reset arms,
both edges of one clock in one process, several edge `if`s in one
process, of one clock or of two (dual-clock RAMs, #2074), a null arm
GATING later reset arms (GHDL dff08 / issue964: `en` is a clock enable,
not an async control), an or of resets, an assert-only `else`, a
`clk'event` edge, and statements beside the edge `if` in an async-reset
`else` -- test/vhdl_edge_shapes, test/vhdl_dual_edge,
test/vhdl_multi_edge_same_clock, test/vhdl_dual_clock_process,
test/vhdl_null_arm_gate, test/vhdl_reset_or_assert_else,
test/vhdl_event_attr_edge, test/vhdl_reset_else_side_stmt.  **What no shape
names is COFACTORED ON THE EDGE** (`VhdlEdgeCofactor`, process.cpp; the
fallback of import_process once both shape lowerings decline): the body is
read twice, `P_e` with `rising_edge(clk)` true (what runs at the edge) and
`P_0` with every edge test false (what runs at any other event), and each
written object is classified by where its assignments sit -- never under an
edge: an always_comb of `P_0`; only under one edge: `always @(edge) P_e`;
both: `always @(edge or R's signals) if (R) P_0 else P_e`, R being the path
condition of the writes outside the edge, one arm per control with the tests
it settles folded away (proc wants the value under an async control
unconditional).  Each process is sliced to its targets and the per-activation
temporaries they read.  It also evaluates an edge test INSIDE A FUNCTION
symbolically (PoC's `registered(clk, REG)` = `ite(REG, rising_edge(clk),
TRUE)`: a flop or a wire by a generic -- one statement was 41 issue317
cases), folds tests over generics (`not g_sync_rst and rst = g_rst_polar`;
`vhdl_param_eval_hook`, which `vhdl_reset_test` uses too), and runs a
parameterless procedure's body in place.  `if (R) P_0 else P_e` is exact only
if no clocked write can take effect while R holds, checked pair by pair (the
clocked write sits in the opposite branch of one of the async write's tests,
or runs before a WHOLE-object async write).  An override of SOME bits after
the edge (`dout(0) <= d2;`, issue2746) splits the object by bit: the bits
one set of async writes covers are a region of their own, and each lowered
process updates only its region's bits (`apply_vhdl_part_mask`).  An
unconditional override after every clocked write makes its region
combinational.  Two controls whose writes are SEQUENTIAL (`if sel .. end
if; if en .. end if;`) can both hold and then the later write wins, so the
later one's arm comes first; controls whose writes exclude each other keep
source order.  Everything else keeps the #2027 error: a target on two edges
(ram41, dpram8, issue3166), an async write in the ELSE of the edge -- the
clock would beat an asserted reset (blinky) --, an override after a PARTIAL
clocked write, a procedure with arguments (subprg02).  test/vhdl_per_bit_override
proves the split against GHDL; GHDL's synthesis of the overlapping
overrides is wrong (a combinational loop), so its reference (ref.vhd) is
checked against the source under `ghdl -r` by tb_ref.vhd.  The result is cached per (process, module): a generic can
settle a test, so one process lowers differently in two parameterisations.
test/vhdl_edge_cofactor proves seven such processes against GHDL with a
bounded clk2fflogic miter (a clocked VARIABLE is not a port, so equiv_induct
cannot pair it with GHDL's register); test/vhdl_edge_fn_unregistered is
the function settled to TRUE beside the registered one, structural only -- GHDL 4.1, CI's, crashes on
it.  The reader refuses to inline IEEE `rising_edge` /
`falling_edge` rather than build combinational logic from its body, and
`To_X01` / `To_X01Z` / `To_UX01` are two-state pass-throughs).
TEXTIO (`write`, `writeline`, ... of std / ieee) is simulation-only and
skipped: since Surelog binds those calls to their library bodies, inlining
std_logic_1164's `write` read its mvl9_to_char table.  A PROCESS
variable of a protected type is imported (its members become
`<var>.<member>` wires and each method is inlined against them,
test/vhdl_protected_type), as is a subprogram that writes variables of
its enclosing process (test/vhdl_subprogram_process_var, #2044).  A
SHARED protected variable, and outer-state writes from a combinational
or async-reset process, are refused with an error naming #2044 rather
than imported without their state, which is how 120 testbench cases (VUnit's `string_ptr_pkg`, OSVVM's
transcript, NVC's protected*) "passed".  Surelog runs with
`-filterprotected`.  A case that
leaves the list is NOT proven: check it against `ghdl --synth` with a
bounded miter (lowercase GHDL's netlist first -- it keeps the source's
case, read_uhdm does not; clk2fflogic, `sat -set-init-zero -seq 20`).
Of the 13 the bare-reset lowering closed, 2 were wrong netlists
(#2006, #2007).  A case whose design is EMPTY after the read
(packages only, a top generic with no default) is `no-top`, not `pass`
(771): the script ends with `tee -o modules.txt ls`, which prints nothing
for an empty design.  `-k @FILE` runs exactly the cases listed in FILE.  It is NOT part of
run_all_tests.sh or the PR gate: the full run takes about 40 minutes on 8
jobs.  `sweep-vhdl.yml` runs it every other day in four shards (`--shard
K/N --json`, then `--report ... --markdown`) and fails on either direction
of the ratchet; a change to or from `timeout` is only reported.  Run it by
hand after a Surelog bump or a VHDL reader change (`./run_vhdl_tests.py
GhdlSynth`, `-k <substring>`).  The rejections are Surelog's:
`--file-surelog-issues` (surelog_issues.py) classifies them by the construct
on the reported source line and opens ONE Surelog issue per construct,
skipping titles already open.  The timeouts in expected.txt were recorded on
a loaded machine and may pass alone.

## A static block-local in a clocked block keeps its value

`always @(posedge clk) begin logic [7:0] acc; acc = acc + d; ... end` and
every VHDL process `variable` have STATIC lifetime: the value survives to the
next clock.  import_always_ff promotes them to module wires first thing
(`create_block_local_wires(stmt, /*static_only=*/true)`), before any of its
paths builds a register set.  Three rules keep that from overreaching:

* a scalar is promoted only if one pass through the body can READ it before
  WRITING it (`read_before_write`); a loop index or `fh = handle; ...` stays a
  per-clock temp, otherwise it becomes a dead flop or an unconnected wire
  (asym_ram_sdp_*, block_local_inarm_nb_read).  A for loop's init / step
  assignments count as writes whatever their blocking flag (Surelog leaves it
  unset there);
* an unpacked array is a MEMORY, as at module level
  (`static_local_array_memory`), with its declaration initializer as a
  $meminit_v2.  A SystemVerilog `logic [3:0] rom [0:3] = '{...}` inside the
  block arrives as an assignment STATEMENT, not an `Expr()`, and is not
  supported yet (whole-array assignment);
* the memory-write path promotes the remaining locals in the SAME epoch
  (`early_promoted_stmt_`), or every static local got a second, undriven
  `<name>$2` wire (sincos).

`lower_vhdl_edge_process` must keep the process's declarations: it used to
replace the body with the clocked statement alone.  Check VHDL results against
GHDL (`ghdl --synth --out=verilog` + a bounded SAT miter), and when they
disagree, run GHDL's simulator: its Verilog output drops the write-through of
a variable written then read in one edge (GhdlSynth mem01/sram02).
Test: test/static_block_local_reg.
