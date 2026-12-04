# checkrtl: Internals

[Back to the checkrtl README](../README.md)

- [Layout](#layout)
- [The connectivity graph](#the-connectivity-graph)
- [Liveness](#liveness)
- [Runtime and memory](#runtime-and-memory)
- [Limits](#limits)
- [Adding a check](#adding-a-check)

## Layout

| File | Content |
|---|---|
| `checkrtl.cc` | The Yosys `Pass`: options, module loop, summary. |
| `conn_graph.h`, `conn_graph.cc` | The connectivity graph (`ModuleGraph`, `DesignGraph`). |
| `liveness.h`, `liveness.cc` | Which nets can reach something observable (`DesignLiveness`). |
| `comb_graph.h`, `comb_graph.cc` | The combinational dependency graph (`CombGraph`, `DesignCombGraph`). |
| `loops.h`, `loops.cc` | The combinational loops, and their annotation on the graph (`ModuleLoops`, `DesignLoops`). |
| `clock_domains.h`, `clock_domains.cc` | Registers, clock and reset sources per module (`ModuleSeq`); clock and reset domains, launch domains and crossings of the elaborated design (`DesignCdc`). |
| `check.h`, `check.cc` | The `Check` interface, the `Reporter`, waivers, the list of checks. |
| `checks/connectivity.cc` | Rules `undriven`, `initonly` and `unused`. |
| `checks/comb_loop.cc` | Rule `combloop`. |
| `checks/multi_driver.cc` | Rule `multidriven`. |
| `clock_elab.h` | Internal: the elaboration behind `DesignCdc`, shared by the rule files that work on the elaborated design. |
| `checks/design_rules.cc` | The rules that work on the elaborated design (`cdc`, `rdc` ...): one shared path from per-instance findings to reports. |
| `tests/` | One subdirectory per rule; in it, per test, a `<name>.sv` or `.il` design, a `<name>.ys` script, and `<name>.expected`: the reports the script must produce. `run_tests.sh` runs them all and compares. A script containing `read_uhdm @UHDM@` also goes through Surelog and the UHDM frontend. |

Build and test from the repository root:

```
cd build && make checkrtl        # build/checkrtl.so
cd build && make test-checkrtl   # runs tests/run_tests.sh
```

The tests check themselves: a test passes when its script succeeds and the
report of every `checkrtl` run in it is the one in `<name>.expected`. When a
report differs, the runner shows the difference. Look at it; if the new
report is right, record it with `tests/run_tests.sh --update`, and if it is
not, fix the code. The numbers in names a frontend makes up (`$and$12`) are
not compared.

`test/checkrtl_sweep.py` runs the command over every test design of the
repository and cross-checks the findings against the RTL; see the end of this
file.

## The connectivity graph

RTLIL does not record who drives or reads a wire. That information is spread
over cell ports, module-level `connect` statements and processes.
`ModuleGraph` collects it once per module.

- **A bit** is one bit of one wire. Bits of a module are numbered densely
  (`BitId` = wire base + RTLIL offset), so per-bit data is a flat array.
- **A node** is anything that drives or reads bits: a module port (the outside
  world), a cell, a process, or a `connect` of a constant.
- **A pin** attaches a node to a bit. It records the node, its role
  (`CellOutput`, `ProcSwitch` ...), the cell port name, and the bit index
  inside that port or signal.
- **A net** is a set of bits joined by wire-to-wire `connect`s: several names
  of one signal. The graph keeps the alias edges and the net of every bit.
- **A copy** is a process assignment that moves a wire bit unchanged
  (`update \q $0\q`). Copies are directed and kept per destination bit.
- **Storage** is compressed adjacency arrays indexed by bit (drivers, readers,
  alias edges, copy sources) and by net (member bits). Because the graph is
  never updated, there is no per-bit allocation.

`DesignGraph` holds one `ModuleGraph` per module, plus the list of cells that
instantiate each module.

### Choices that affect the results

- **`connect a b` between two wires is an alias, not a direction.**
  uhdm2rtlil writes `connect \arr[3] \arr [15:12]` whether the element or the
  flat array is the side that gets written, so the order of the operands says
  nothing about who drives whom. A check finds the driven end of a net by
  looking for its real drivers, then walks outward from there.
- **A net with no driver is reported once**, under one of its names, with the
  other names listed. Yosys `check` reports the same nets; it differs in that
  it does not count a `switch` signal as a use, so it misses an undriven case
  selector.
- **Processes are read directly.** Case actions and sync updates are drivers
  of their left-hand side. Assignment values, `switch` signals, `case` values,
  sync signals and memory-write operands are readers. A process with an `init`
  rule is an `initial` block: what it assigns is a power-up value, not a
  driver. (`read_verilog` in this Yosys emits an `initial` block as an ordinary
  always-active process, so `initonly` needs `read_uhdm`.)
- **Cell port direction** comes from `Cell::input()` / `Cell::output()`, which
  is why `hierarchy` must have run. A port with no known direction counts as
  both driver and reader. The pass prints how many such bits each module has.
- **Module ports** are judged by how the module is used. An input is driven
  from outside and an output is read from outside for a top module; for any
  other module, only if at least one instance connects the input, or reads
  the net it puts on the output. So an output that no instance uses is
  `unused` ("not read by any instance of the module"), and an input that no
  instance connects is `undriven` if the module reads it.
- **Constants** are not bits of the graph. A wire driven by a constant,
  including an all-`x` constant, is driven.

## Liveness

A net is live when its value can reach an output of a top module, a live
register, a memory write, an assertion or `$display`, or an instance of a
module that is not in the design. `DesignLiveness` computes it as one fixpoint
over the whole design:

- an output of a module is live when the net connected to it is live in at
  least one instance, or when the module is a top module;
- an instance input is live when the port is live inside the module.

The result is per module: a net is live if it is live in some instance. A top
module is one that no other module instantiates. A top module with no output
port is a testbench; the outputs of its instances are then taken as observed,
or nothing in the design would be.

## Runtime and memory

After the report, the command prints where its time and memory went, one line
per step (steps under 5 ms are left out):

```
checkrtl resources: 4.10 s, peak memory of the process 181 MB
  1 combinational graph                  0.17 s       +0 MB
  3 elaboration and tracing              0.27 s       +0 MB
  4 depth                                1.30 s      +48 MB
  4 launch domains                       0.85 s       +0 MB
  4 cdc, rdc, rstsync                    1.22 s      +32 MB
```

The digit is the phase; the memory column is how much the resident memory of
the process grew during the step.

The work is of two kinds:

- **per module**: the connectivity graph, the combinational graph, the loop
  analysis and the module-level rules. Their cost grows with the number of
  distinct modules. They are independent from one module to the next (the
  combinational graph of a module only needs the ones of the modules it
  instantiates, so the hierarchy is built one level at a time, leaves first),
  and `-mt <n>` runs them on `<n>` threads.
- **per instance**: the elaboration, the clock and reset tracing and the
  design-level rules (`cdc`, `rdc`, `depth` ...). Their cost grows with the
  number of instances. They walk one graph of the whole design and stay on one
  thread.

The report does not depend on the number of threads: the findings are sorted
before they are printed, and the sweep checks it (`checkrtl_sweep.py --mt 4
--strict` compares every report with the one recorded single-threaded).

Measured on 64 Ibex cores under one wrapper (2,400 instances, 12 million
nodes in the design graph), on a 32-thread machine:

| Design | `-mt 1` | `-mt 4` | `-mt max` | memory used by checkrtl |
| --- | --- | --- | --- | --- |
| modules shared (30 modules) | 4.1 s | 3.9 s | 4.0 s | about 80 MB |
| every instance its own module (`uniquify`: 2,398 modules, 4.7 M wire bits) | 27 s | 12.5 s | 8.6 s | about 1 GB |

With shared modules nearly all the time is per instance (`depth`, `cdc`), and
threads do not help. With many distinct modules the per-module steps dominate
(the combinational graph alone goes from 11.4 s to 0.8 s), and what is left
is the per-instance part and the liveness analysis, which is also serial.

## Limits

- **A variable used only inside its own procedural block** cannot be told from
  an unused one in RTLIL. Combinational variables are therefore left to `-all`.
  Loop variables and block-local variables that the frontend evaluates away
  still show up as `unused` declarations (about 60 findings on the test suite).
  Removing both needs the frontend to mark the wires the source reads, the way
  it already marks the ones the source assigns (`uhdm_src_lhs`).
- **A use that a parameter disables** is no use: `x` in
  `assign y = (P != 0) ? f(x) : '0` is reported as unused when `P` is 0.
- **Unpacked arrays** are one wire per element in RTLIL. Findings on whole
  elements are grouped into one finding per array.
- The `unused_bits` attribute is not read.

## Adding a check

1. Implement `Check` in `checks/<name>.cc`: list the rules it owns in
   `rules()`, and report through the `Reporter` in `run()`.
2. Declare its factory at the bottom of `check.h` and add it to `all_checks()`
   in `check.cc`.
3. Add the file to `CHECKRTL_SOURCES` in the top-level `CMakeLists.txt`.
4. Add `tests/<rule>/<name>.sv` and `tests/<rule>/<name>.ys`, ending the script with
   `checkrtl -expect <rule> <n>`; create `<name>.expected` with
   `tests/run_tests.sh --update`, and read it before committing it.
