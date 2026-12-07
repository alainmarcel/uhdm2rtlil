# checkrtl

A Yosys command that checks structural properties of RTLIL **after `hierarchy`
and before synthesis**, while the design still has its vectors, its arithmetic
operators over slices of signals, and its processes.

```
yosys -m build/checkrtl.so -p "read_uhdm slpp_all/surelog.uhdm; hierarchy -check -top top; checkrtl"
```

`checkrtl` never modifies the design. RTLIL is treated as immutable, and so is
the graph built from it.

It works on what the RTL describes, so run it before technology mapping. On a
mapped netlist the flip-flops are cells of a library (`FDRE`, `SB_DFF`), whose
clock pins it does not know: it then finds no clock domain, and prints a
warning that says so rather than a report that reads like a clean design.

## Which Yosys

- **Yosys 0.71 or later.** The plugin uses the identifier interface of 0.71
  (`kernel/twine.h`) and does not compile against 0.70 or earlier.
- **The same Yosys it was built against.** A plugin runs only in the Yosys
  whose headers it was compiled with; in another one, `checkrtl` prints both
  version lines and stops with status 1. See
  [The yosys the plugin is built for](docs/internals.md#the-yosys-the-plugin-is-built-for).
- C++20, as Yosys itself requires since 0.70.

The build of this repository compiles the plugin against the Yosys it pins in
`third_party/yosys` and installs in `out/current/bin/yosys`.

## What it checks

- **Structure**: undriven, unused and multiply driven signals, combinational
  loops, inferred latches, assigned `x`, stuck registers, port width
  mismatches, tri-state drivers, deep combinational paths, state machines,
  dead logic, `full_case` / `parallel_case` that do not hold.
- **Clocks and resets**: the clock and reset domains of the design, clock and
  reset domain crossings with their synchronizers, reconvergence, buses
  synchronized bit by bit, clock gating, clocks used as data, reset
  synchronizers, reset glitches, mixed reset styles, both clock edges.
- **Design for test**: with a test mode pin (`-testmode`), the clocks and
  asynchronous resets a tester does not control, and the unknown values a
  scan flip-flop would capture; an entropy and a SCOAP measure of the least
  controllable and least observable signals of every module; a DFT score for
  the design that names its worst modules.
- **Against other inputs**: a constraint file (SDC) checked against the
  clocks found, required and forbidden connections, power domain isolation.
- **Reports**: a text report that is stable from run to run, a JSON file,
  and waivers by rule, module, signal, source, clock domain or instance.

It runs on what `read_uhdm` or `read_verilog` produce, on
whole SoCs (OpenTitan Earlgrey in about a minute).

## Documentation

| | |
|---|---|
| [Rules and options](docs/rules.md) | The table of every rule and of the command's options. |
| [An example report](docs/example.md) | A small design and the report it gets with every rule on. |
| [Structural rules](docs/structure.md) | Drivers, loops, latches, x, widths, tri-state, depth, state machines, dead logic. |
| [Clocks, resets and crossings](docs/clocks_resets.md) | Clock and reset domains, crossings, synchronizers, clock gating, reset coding. |
| [Design for test](docs/dft.md) | Scan rules with a test mode pin, and the testability measures. |
| [Constraints, specifications and waivers](docs/inputs.md) | What the checker reads besides the design: SDC, connection rules, power domains, waivers. |
| [Models of black boxes](docs/models.md) | `checkrtl_models`: plain-RTL models of vendor primitives and one-clock cores, read in place of the black boxes. |
| [Internals](docs/internals.md) | Source layout, the graphs, runtime and memory, limits, how to add a check. |
| [Tests and sweeps](docs/testing.md) | The unit tests, the sweep over the repository's tests, the large cores, the regression on the top cores. |
| [Results on the top cores](../../../test/checkrtl_regression/results.md) | Violations, run time and peak memory of `checkrtl -rule all` on the top module of every core the repository sweeps. |

## A first look

For a small design with a clock gate, a divided clock, a register on the
other clock edge and an undriven wire, the report ends with:

```
Summary
  rule           violations   waived
  clkedge                 1        0
  clkgate                 1        0
  dftclk                  2        0
  dftscan                 2        0
  dftscore                2        0
  dftx                    1        0
  rststyle                2        0
  testability             6        0
  undriven                1        0
  unused                  2        0
  total                  20        0
```

The design, the command and the full report are in
[An example report](docs/example.md).

## Regression on the top cores

`test/checkrtl_regression.py` runs every rule on the top module of each core
the repository sweeps (Ibex, rp32, CVA6, Caliptra, Pavona, OpenTitan
Earlgrey, VeeR, BlackParrot, BOOM, Rocket Chip, XiangShan, OpenPiton, ...:
the list is `test/checkrtl_regression/cores.json`). For each core it fetches
the sources when they are not in the repository, elaborates with Surelog,
and runs `read_uhdm`, `hierarchy` and `checkrtl -rule all`:

```
python3 test/checkrtl_regression.py --max-violations 1000   # every core
python3 test/checkrtl_regression.py veer-el2 cva6    # these two
python3 test/checkrtl_regression.py --max-mb 10000   # those that fit in 10 GB
python3 test/checkrtl_regression.py --list           # the names
```

It prints one line per core: the status, the flip-flop bits, the violations
and the waived ones, and the wall-clock time and peak memory of the
elaboration and of the check (`--show` adds the violations, one per line).
The same data, with the count of each rule, goes to
`build/checkrtl_regression/results.json`, and each core's report, JSON and
logs to `build/checkrtl_regression/<core>/`.

The run checks itself. The violations of each core are recorded in
[`test/checkrtl_regression/expected/`](../../../test/checkrtl_regression/expected):
for each one the rule, the kind, the module, the signal and the source
location. Any difference is an error, and the run prints the violations that
appeared (`+`) and those that went away (`-`). `--update` records the run
instead. `--max-violations N` keeps the first `N` violations of each rule in
the report, the record and the comparison; it is off by default, and the
record and the nightly runs use 1000, which keeps the 68 recorded files at
9.5 MB. The table of the recording run, with its times and memory, is in
[`results.md`](../../../test/checkrtl_regression/results.md).

The workflow `checkrtl-regression.yml` runs the cores that fit in the memory
of a hosted runner, a share of them each night, so that a week covers them
all. [Tests and sweeps](docs/testing.md#regression-on-the-top-cores) has the
details.
