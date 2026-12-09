# checkrtl: Constraints, specifications and waivers

[Back to the checkrtl README](../README.md)

- [Constraints (SDC)](#constraints-sdc)
- [Connectivity specification](#connectivity-specification)
- [Power domains](#power-domains)
- [Waivers](#waivers)

## Constraints (SDC)

`-sdc <file.sdc>` gives the checker the constraint file the design is
synthesized and timed with. The reader (`sdc.cc`) takes the commands as they
are usually written, one per line with `\` to continue, `[get_ports x]`,
`[get_pins u_a/x]`, `[get_nets ...]` and `{a b}` lists. It does not run Tcl:
no loops, procedures or expressions. A variable is read when it is set to a
word, a list or a query (`set a [get_clocks clk_a]`) and used as `$a`.
Commands it has no use for are counted and skipped.

### The mode: `set_case_analysis`

A design is analysed in a mode. Without one, a reset muxed with a scan reset
has two sources and a clock behind a test mux is two clocks, and `cdc` and
`rdc` report crossings that only exist in test mode.

The constants of the RTL itself are propagated the same way, with or without
a constraint file: a parameter folded into `FALL_THROUGH & push_i` cuts what
depends on `push_i` there, so a loop, a path or a latch that only exists for
another value of the parameter is not reported.

```tcl
set_case_analysis 0 [get_ports test_en_i]
```

The constants are pushed through the design before the combinational graph
is built (`constants.cc`), with three values (0, 1, unknown):

- through cells: a mux with a known select gives its selected input, an AND
  with a 0 is 0, a cell whose inputs are all known is evaluated;
- through the constants of the RTL itself (`assign x = 1'b0`);
- down into an instance, when every instance of the module gets the same
  value on that input, and back up for outputs that became constant.

The combinational graph then leaves out what the constants cut: no arc into
a constant net, only the selected input of such a mux, only the taken branch
of an `if` or `case` on a constant. Every analysis that follows sees the
design in that mode: loops, clock and reset tracing, crossings, depth.

On Ibex lockstep, where the reset of the shadow core is muxed with
`scan_rst_ni` under `test_en_i`, this one line takes the reset domains from
`{rst_ni, test_en_i, scan_rst_ni}` and `rst_ni` to `rst_ni` alone, and `rdc`
from 29 findings to none.

Limits: a value is kept per module, so a `set_case_analysis` on a pin of a
module with several instances is not applied (a warning says so), while a
constant that reaches the instances of a module from above with different
values is: those instances are analysed as separate modules; logic in
always blocks is not evaluated, only the branch a constant selects is kept.

### The constraints are the reference: rule `sdc`

The constraint file is the source of truth. It says what the clocks of the
design are, which of them are asynchronous to each other and which signals
are constant; the design is checked against it, and what does not match is an
error of rule `sdc` (`checks/sdc_check.cc`):

| Kind | The design does not match because |
| --- | --- |
| `no_object` | A clock, or the `-source` of a generated clock, is on an object that is not in the design. |
| `case_analysis` | A `set_case_analysis` cannot be applied: no such signal, or a pin of a module with several instances. |
| `unconstrained` | A clock root of the design is no clock of the file: its flip-flops are not timed. A root held constant by `set_case_analysis` is not a clock in this mode. |
| `not_a_clock` | A clock of the file is on a signal that clocks no flip-flop. |
| `not_generated` | A `create_generated_clock` whose target does not come from its `-source` in the design. |
| `undeclared_crossing` | Signals go from one clock of the file to another and no `set_clock_groups` declares the two asynchronous (or exclusive): the constraints time those paths as synchronous. One error per pair of clocks, with the number of crossings and how many have no synchronizer. |
| `same_clock` | Two clocks the file declares asynchronous are one clock in the design. A generated clock is the clock that reaches it through its `-source`: the generated clocks of the two inputs of a clock multiplexer (`-add`) are two clocks. With `-master_clock` it is that clock alone: a clock forwarded from one of them is not the other. |
| `clock_mux` | Two clocks of the file are combined in logic (a clock multiplexer) and clock flip-flops, and the file has neither a `create_generated_clock` on the output nor a `set_clock_groups` that declares the two exclusive (or asynchronous). The finding is on the select. |
| `unknown_clock` | `set_clock_groups` names a clock the file does not define. |
| `unbounded_skew` | A multi-bit Gray pointer of an asynchronous FIFO crosses between two clocks that a `set_clock_groups` or a `set_false_path` cuts, and nothing bounds the skew between its bits: no `set_bus_skew` on its registers or on the two clocks, no `set_max_delay -datapath_only` between the clocks or to a register of the capturing clock in that instance. The cut removed the bound the Gray code relies on. |
| `coexisting_clocks` | `set_clock_groups -physically_exclusive` between two clocks on different signals that each clock flip-flops of their own: they run at the same time, so the paths between them are left untimed by mistake (at most they are `-asynchronous`). Physically exclusive clocks share one net (the `-add` generated clocks on the output of a clock multiplexer). |
| `no_path` | A `set_false_path` or `set_max_delay` between clocks of the design that exchange no signal, either way: the exception matches nothing (a renamed clock, a stale constraint). Not reported for a virtual clock (the ports are not crossings), a cut within one clock, or when `cdc` is off and the crossings were not looked for. |

Because the file is the reference, it also changes what the other rules see:

- the clock domains of the report carry the names of the constraints:
  `cpu_clk (pll_cpu_clk)`;
- `cdc` reports a crossing only between clocks the file declares
  asynchronous. Between two clocks it does not, there is nothing to
  synchronize as far as the constraints go; the pair is one
  `undeclared_crossing` instead of a `cdc` finding per register. A domain
  that is no clock of the file (`unconstrained`) keeps its `cdc` findings.

A clock can be named by where it is: `get_clocks -of_objects [get_pins
u_pll/CLKOUT0]` is the clock (or clocks) the file defines on that pin, port
or net, or the clock derived there at the output of a clock generator. A
signal with no clock of the file on it is an `unknown_clock`.

`set_clock_groups` follows SDC: clocks in different `-group`s of one command
are asynchronous to each other; with a single `-group`, its clocks are
asynchronous to every other clock.

A crossing is also declared by a path cut between the two clocks:
`set_false_path -from [get_clocks a] -to [get_clocks b]`, or `set_max_delay
-datapath_only` with the same ends. It holds for that direction only: with no
cut from `b` to `a`, a crossing that way is still an `undeclared_crossing`. A
side that is not given is every clock. A clock such a command names and the
file does not define is an `unknown_clock`.

A crossing can also be declared one register at a time, as FPGA constraints
often do for the first flop of a synchronizer: `set_false_path -to <register>`
or `set_max_delay -datapath_only <d> -to <register>`. The register is named
by its cell or its data pin (`u_a/sync_reg[0]`, `u_a/sync_reg[0]/D`), with or
without the `_reg` a synthesis tool adds to the signal name, with `*` for any
text, or through `get_pins -of_objects [get_cells -hier -filter {NAME =~ ...}]`.
With a pin filter, `get_pins -filter {REF_PIN_NAME =~ S*} -of_objects <cells>`
is the pins of those cells with that name (`u_mux/S*`).
A crossing that ends on such a register is not an `undeclared_crossing`, and
rule `cdc` checks it like any other. An end that matches no register of the
design is a `no_object`.

#### The exceptions themselves

A wrong timing exception is the most dangerous constraint bug: it switches the
timing check off exactly where a real failure hides, and no tool complains.
Rule `sdc` therefore also checks the exceptions against what the design does
(issue #1952): `unbounded_skew`, `coexisting_clocks` and `no_path` above.
`set_bus_skew -from <objects> -to <objects> <d>` is read for this: its
registers are named like the ends of a path cut, a name that matches no
register is a `no_object`, and `[get_clocks ...]` ends bound the skew between
those clocks.

Not checked yet: whether a false path or a clock group covers a crossing that
has no synchronizer (rule `cdc` reports that crossing, without naming the
exception), and multicycle paths (`set_multicycle_path` is skipped).

A signal that reaches clock pins only together with a clock of the file (the
select of a clock multiplexer, the enable of a clock gate) is not
`unconstrained`: it is not a clock the file forgot.

An error on an object that does not exist is on no signal of the design; it
is listed under the top module with the name of the object.

```
Constraints: sdc_async.sdc
  4 clocks, 1 case-analysis bit (3 nets constant)

  sdc: the design does not match its constraint file (-sdc), which is the reference
    1. sdc.clk  [same_clock]  sdc.sv:17.24-17.27
        clocks clk and clk_alias are declared asynchronous by the constraints, but both are this
        clock in the design
    3. sdc.div  [not_generated]  sdc.sv:55.11-55.14
        generated clock div_clk of the constraints (sdc_async.sdc:8) is declared with source `clk`,
        but in the design this signal comes from clk_b
    4. sdc.ghost  [unknown_clock]
        set_clock_groups (sdc_async.sdc:10) names clock `ghost`, which the constraints do not define
```

Objects are found by name: `[get_ports clk]` is the top-level port,
`[get_pins u_pll/clk_o]` the signal `clk_o` of instance `u_pll`. Technology
pin names of a netlist (`u_reg/Q`) are not known to RTL. A domain with
several roots (a clock mux) is not matched to one clock of the file.

## Connectivity specification

Some connections are part of the specification of a chip: this interrupt goes
to that pin of the controller, the scan enable reaches every wrapper, nothing
in the secure block reaches the debug port. `checkrtl -connections
<file.json>` takes a list of them, and `connspec` checks each one on the
elaborated design (`checks/connspec.cc`):

```json
{"connections": [
  {"from": "u_timer.irq",  "to": "u_intc.irq_in[3]", "expect": "direct"},
  {"from": "u_fifo.full",  "to": "ready",            "expect": "comb"},
  {"from": "d",            "to": "q",                "expect": "any"},
  {"from": "u_key.secret", "to": "debug_out",        "expect": "none",
   "reason": "key material must not be observable"}
]}
```

A name is a path of instance names from the top module, then a signal of that
instance, then an optional bit or range: `u_a.u_b.sig`, `sig[3]`, `sig[7:4]`.

| `expect` | Meaning |
|---|---|
| `direct` | The same wire: `to` is `from`, bit for bit, through module ports, continuous assignments and plain copies only. |
| `comb` | A combinational path from some bit of `from` to some bit of `to`. |
| `any` | A path, through logic and registers. |
| `none` | No path at all. |

Findings are on the `to` signal: `missing` when an expected connection is not
there (saying, for `direct`, whether there is logic on the way), `forbidden`
when a path exists that should not. A name that does not exist in the design
is an error. Without a file the rule checks nothing.

## Power domains

When a power domain is switched off, its outputs float; every signal that
leaves it for logic that is still powered must go through an isolation cell.
RTLIL carries no power intent, so the domains come from a file, `checkrtl
-power <file.json>` (`checks/power.cc`):

```json
{"domains": [
   {"name": "PD_CORE", "instances": ["u_core", "u_dbg.u_trace*"]},
   {"name": "PD_AON",  "instances": ["u_pmu"], "switchable": false}
 ],
 "isolation": ["*_iso", "iso_*"]}
```

A domain is a set of instances, by their path from the top module (`*` and
`?` are wildcards); everything below such an instance belongs to the domain,
unless it is given to another one. What is in no domain is the top domain,
always on. `isolation` lists the modules that are isolation cells.

For every output of a switchable domain, `power` follows the wire, up and
down the hierarchy, until it is used: by an operator, a condition, a
register, or an output of the design. A use inside an isolation cell is what
should happen; a use anywhere else outside the domain is a `no_isolation`
finding on the output of the domain, naming the first such use.

Not checked: that the isolation cell is in a domain that stays on, its
enable, level shifters, and retention. A domain no instance belongs to is an
error. Without a file the rule checks nothing.

## Waivers

A waiver records that a finding is known and accepted. A waived finding is
logged (without being a warning), is not counted, does not trip `-assert` or
`-expect`, and is marked `"waived": true` with its reason in the JSON output.

- **In a file**, with `-waivers <file.json>`: a JSON list, or
  `{"waivers": [...]}`, of objects with a `reason` and any of `rule`, `kind`,
  `module`, `signal`. A field that is left out matches everything; `*` and `?`
  are wildcards. `module` is the module name without its parameter suffix;
  `signal` is the wire name (the array name for a grouped finding).
  A finding about a path (`cdc`, `rdc`, `reconv`, `cdcbus`, `rstsync`) can
  also be chosen by where it comes from, which is what one usually accepts
  (a configuration register, an asynchronous FIFO), rather than by each wire
  it ends on:
  - `source`: the launching register or memory, by its name in the design,
    as the finding prints it (`u_cfg.mode_q`, `memory u_fifo.storage`); for
    `cdcbus` the bus, and for `reconv` the list of signals (use wildcards:
    `*fifo_wptr_gray*`);
  - `from`, `to`: the launching and the capturing domain. With constraints a
    domain is printed `clk_main (clk_main_i)`; the pattern may be the name
    in the constraints, the root in the design, or both as printed. When
    the signal carries several domains, `from` must match each of them;
  - `instance`: the instance the finding is in (the first one, when the
    finding stands for several instances of a module).

  A finding with no source, domain or instance is not covered by a waiver
  that asks for one.
- **On the signal**: `(* checkrtl_waive *)` waives every rule on that wire,
  `(* checkrtl_waive = "cdc unused" *)` the rules listed.

```json
{"waivers": [
  {"rule": "cdc", "module": "cdc_fifo", "signal": "rdata",
   "reason": "FIFO data: the word is stable when the read pointer reaches it"}
]}
```

A waiver in the file that covers no finding is reported, so a stale or
misspelt waiver does not go unnoticed.
