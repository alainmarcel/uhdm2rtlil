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
| [Tests and sweeps](docs/testing.md) | The unit tests, the sweep over the repository's tests, the large cores. |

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
