# checkrtl: Internals

[Back to the checkrtl README](../README.md)

- [Layout](#layout)
- [The models of checkrtl_models](#the-models-of-checkrtl_models)
- [Installation](#installation)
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
| `constants.h`, `constants.cc` | The constants of case analysis (`-testmode`, `set_case_analysis`), propagated before the rules run. |
| `sdc.h`, `sdc.cc` | The reader of the constraint file given with `-sdc`. |
| `checks/*.cc` | The other rule files, one per family of rules (`latch.cc`, `clock_rules.cc`, `reset_rules.cc`, `dft.cc`, `testability.cc` ...). |
| `models.cc` | The second `Pass` of the plugin, `checkrtl_models`: the search for a model of each black box, the clocked shells of `-one-clock`. It holds no model text. |
| `models/` | The models that come with the plugin, one file `<module>.sv` per block. The only copy in the sources. |
| `version_guard.h`, `version_guard.cmake` | The check that the plugin runs in the yosys it was built for. |
| `models_embed.cmake` | Build script: turns the files of `models/` into `models_builtin.inc`, the copies kept in the plugin. |
| `LICENSE.models` | The licence of the files of `models/`. |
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

## The models of `checkrtl_models`

A model is a file, found when the command runs. Nothing about a model is
compiled: `models.cc` only knows where to look
([Models of black boxes](models.md) has the user's view).

| Where | What | Made by |
|---|---|---|
| `src/plugins/checkrtl/models/<module>.sv` | the source of a model that comes with the plugin; its line `// checkrtl_model: <text>` is the description `-list` and the help print | hand |
| `build/checkrtl_gen/models_builtin.inc` | every file of `models/` as one `{"<module>", R"CHECKRTL_SV(...)CHECKRTL_SV"},` entry, included by `models.cc` | `models_embed.cmake` |
| `build/checkrtl_models/` | a copy of `models/`, next to `build/checkrtl.so` | the build |
| `<prefix>/share/yosys/checkrtl_models/` | the same copy, in the share directory of yosys (`out/current/share/yosys/` for the build of this repository) | the build |
| `tests/models/` | the tests: `stubs.sv` (black-box declarations), `extra/` and `user/` (directories of models given with `-dir`), `models.ys` | hand |

The search of `execute()` in `models.cc`, first match wins:

1. `-one-clock` / `-one-clock-file`: `make_shell()` builds the model from the
   ports of the declaration;
2. the `-dir` directories, in the order given (`split_path()` splits a `:`
   list);
3. the directories of `$CHECKRTL_MODELS_PATH`;
4. `installed_dirs()`: `checkrtl_models/` next to the plugin (`plugin_dir()`
   asks `dladdr` where `checkrtl.so` was loaded from), then
   `proc_share_dirname() + "checkrtl_models"`;
5. `embedded_models[]`, the copies in the plugin.

`-no-builtin` leaves out 4 and 5. `models_in()` lists a directory: a file
`<module>.sv` or `<module>.v` is a model of `<module>`, and `.sv` is taken
when both exist. A directory that does not exist is skipped.

A model from 4 or 5 is parsed under the file name `checkrtl_models/<module>.sv`
whatever directory it was found in, so the source locations in the reports,
and the `.expected` files of the tests, are the same on every machine. A
model from 2 or 3 keeps the path it was given with.

To add a model to the plugin: add `models/<module>.sv` with a
`// checkrtl_model:` line and a test in `tests/models/`, then `make checkrtl`.
The file list is a `CONFIGURE_DEPENDS` glob, so the build sees the new file,
copies it to the two directories and regenerates the `.inc`.

## Installation

`make checkrtl` (part of the default build) leaves:

| File | Use |
|---|---|
| `build/checkrtl.so` | `yosys -m build/checkrtl.so` |
| `build/checkrtl_models/` | found as "next to the plugin" |
| `<prefix>/share/yosys/plugins/checkrtl.so` | `yosys -m checkrtl`, with the yosys of `<prefix>` |
| `<prefix>/share/yosys/checkrtl_models/` | found through the share directory of yosys |

`<prefix>` is `INSTALL_DIR` of the top-level `CMakeLists.txt`, `out/current`
by default.

To install the plugin for another yosys, built from the same version (the
plugin is compiled against its headers by `yosys-config --build`): copy
`checkrtl.so` to `<its prefix>/share/yosys/plugins/` and `checkrtl_models/`
to `<its prefix>/share/yosys/`, or keep the two side by side anywhere and
load the plugin by path. A `checkrtl.so` copied alone still works: it falls
back on the copies it holds, and `checkrtl_models -write <directory>` writes
them out as files. `checkrtl_models -list` shows which files a given
installation finds.

To compile the plugin without the top-level CMake build, make the embedded
copies of the models first: `models.cc` includes `models_builtin.inc`.

```
cmake -DSRC=src/plugins/checkrtl/models -DOUT=<dir>/models_builtin.inc \
      -P src/plugins/checkrtl/models_embed.cmake
yosys-config --build checkrtl.so src/plugins/checkrtl/*.cc \
      src/plugins/checkrtl/checks/*.cc -O2 -I<dir> -Isrc/plugins/checkrtl
```

### The yosys the plugin is built for

A plugin is compiled against the headers of one yosys. Built for another
one it loads, answers `help`, and then crashes when a command runs, or reads
the design wrongly. The build therefore records the version line of its
yosys (`yosys -V`, in `checkrtl_gen/yosys_built_for.inc`, written by
`version_guard.cmake`), and `checkrtl` and `checkrtl_models` compare it with
the yosys they run in before they touch the design (`version_guard.h`). When
the two differ the command prints both lines and yosys exits with status 1.

The comparison is of the whole line, so the same sources built with another
compiler also differ: `CHECKRTL_ANY_YOSYS=1` in the environment runs the
plugin all the same. A plugin compiled by hand without
`yosys_built_for.inc` has no check; to have it, add

```
cmake -DYOSYS=<yosys> -DOUT=<dir>/yosys_built_for.inc \
      -P src/plugins/checkrtl/version_guard.cmake
```

before `yosys-config --build ... -I<dir>`.

A tool that drives the plugin should still probe it with a run on a small
design, not with `help`: a plugin older than this check has no guard.

### Optimization level

`yosys-config --build`, which compiles the plugin, passes no optimization
level, so the build rule adds one: `-O2` (`-O0 -g` in a Debug build). The
same flags go to `extract_clocks_resets.so`; the reader is a CMake target
and takes the level of the build type (`-O3` in Release). To override the
level of all three plugins:

```bash
cmake -DUHDM2RTLIL_PLUGIN_OPT_FLAGS="-O1 -g" ..
```

The configure step prints the flags in use (`Plugin optimization: ...`).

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
