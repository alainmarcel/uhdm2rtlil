# checkrtl

A Yosys command that checks structural properties of RTLIL **after `hierarchy`
and before synthesis**, while the design still has its vectors, its arithmetic
operators over slices of signals, and its processes.

```
yosys -m build/checkrtl.so -p "read_uhdm slpp_all/surelog.uhdm; hierarchy -check -top top; checkrtl"
```

`checkrtl` never modifies the design. RTLIL is treated as immutable, and so is
the graph built from it.

## Rules

| Rule | Finding |
|---|---|
| `undriven` | A signal that is read, can reach something observable, and has no driver. |
| `initonly` | The same, but the signal has a power-up value: an `init` attribute or an `initial` block. |
| `unused` | A signal that is driven but never read, or a declaration that is not connected at all. |
| `combloop` | A combinational loop: a signal that depends on itself with no register in between. |
| `multidriven` | A signal with more than one driver. |
| `cdc` | A signal that crosses to another clock domain without a synchronizer. |
| `rdc` | A signal that crosses to another reset domain without a synchronizer. |
| `rstsync` | An asynchronous reset that reaches flip-flops without a reset synchronizer of their clock. |
| `latch` | A latch inferred from a combinational block that does not assign a variable on every path. |
| `clkdata` | A clock sampled as data, or a clock computed from register outputs. |
| `rstclk` | An asynchronous set or reset that is also used as a clock. |
| `rstglitch` | An asynchronous reset computed from two or more register outputs. |
| `rstmix` | One reset signal used with both polarities in a module. |
| `rststyle` | Reset styles mixed in one module: asynchronous and synchronous, or active high and active low. Only with `-rule rststyle`. |
| `clkedge` | Flip-flops on both edges of one clock in a module. |
| `testability` | The least controllable and the least observable signals of every module. Only with `-rule testability`. |
| `xctrl` | A register with no reset that decides what other registers capture. Only with `-rule xctrl`. |
| `rstenable` | A register with no reset written in the block of registers that have one. Only with `-rule rstenable`. |
| `clkgate` | A clock gated by an enable that no latch holds, or that the wrong latch holds. |
| `looppath` | A clock or an asynchronous reset that goes through a combinational loop. |
| `reconv` | Signals synchronized separately from one clock domain and then combined. |
| `cdcbus` | Bits of a bus synchronized one by one and then looked at together. |
| `cdcdup` | One signal synchronized into one clock in more than one place. |
| `oneclock` | A module below the top with registers in more than one clock. Only with `-rule oneclock`. |
| `cdcpulse` | A signal synchronized into a clock too slow to see a one-cycle pulse, with nothing coming back. Only with `-rule cdcpulse` and `-sdc`. |
| `xsource` | An `x` assigned to a signal that can reach an output or a register. |
| `stuck` | A register that only ever gets one constant, or its own value. |
| `portwidth` | A signal connected to a wider port. |
| `tristate` | Tri-state drivers that can fight, or that are not at a port. |
| `depth` | A combinational path with more levels of logic than `-max-depth`. |
| `fsm` | A state that cannot be reached, or that no case item handles. |
| `dead` | An instance or a case item that can have no effect. |
| `casepragma` | A case declared full or parallel (`full_case`, `parallel_case`, `unique`, `priority`) that is not. |
| `connspec` | A connection required or forbidden by the `-connections` file. |
| `power` | An output of a switchable power domain used with no isolation cell. |
| `sdc` | The design does not match its constraint file (`-sdc`), which is the reference: clocks, generated clocks, clock groups, case analysis. Only with `-sdc`. |

Options (`help checkrtl` prints the same list):

| Option | Effect |
|---|---|
| `-rule <id>` | Run only this rule. Repeatable. Default: all rules. |
| `-public` | Report only wires with a public name (skip `$` wires). |
| `-all` | Also report what the rules leave out by default; see below. |
| `-connections <file.json>` | For `connspec`: the connections the design must or must not have. |
| `-power <file.json>` | For `power`: the power domains and the isolation cell modules. |
| `-testability-measure entropy\|scoap` | For `testability`: what the signals are ranked by (default `entropy`). |
| `-testability-points <n>` | For `testability`: report the `<n>` lowest signals of each module for each measure (default 3). |
| `-max-depth <n>` | For `depth`: report combinational paths of more than `<n>` levels (default 40). |
| `-sdc <file.sdc>` | The constraint file of the design: `set_case_analysis` gives the mode it is analysed in, the clocks are what rule `sdc` checks. See [Constraints](#constraints-sdc). |
| `-mt <n>` | Use up to `<n>` threads (0 to 512, or `max`; default 1), like the Surelog option of the same name. See [Runtime and memory](#runtime-and-memory). |
| `-max-pins <n>` | Name at most `n` drivers or users per finding (default 3). |
| `-assert` | Fail if there is any finding. |
| `-expect <id> <n>` | Fail unless rule `<id>` has exactly `n` findings. Used by the tests. |
| `-sync-modules <file.json>` | For `cdc`: module names to trust as synchronizers. |
| `-waivers <file.json>` | Findings that are known and accepted; see "Waivers". |
| `-json <file>` | Also write the report to `<file>` as JSON; see "Output". |
| `-max-violations <n>` | List at most `n` violations of each rule in the printed report (default 100, 0 for all). The counts and the JSON file are always complete. |

The count of each rule is also stored in the scratchpad as `checkrtl.<id>`.

### Output

The command ends with a report, between two marker lines. It lists the clocks
and the resets of the design, then every violation, grouped by rule and in a
fixed order (module, signal, bit), then the counts. Waived violations are
listed after the others of their rule, marked `WAIVED`, with the reason.

```
==== checkrtl report ====

Clocks: 2 domains, 12 flip-flop bits
  clk_a                        4 flip-flop bits (4 on the clock itself)
  clk_b                        8 flip-flop bits (8 on the clock itself)

Resets: 1 asynchronous, 1 synchronous
  rst_n                        8 flip-flop bits (asynchronous, active low)
  clear                        4 flip-flop bits (synchronous, active high)
  (no reset)                   2 flip-flop bits

Violations: 2, 1 waived

  cdc: a signal that crosses to another clock domain without a synchronizer
    1. top.leak [3:0]  [single_flop]  top.sv:21.17-21.21
        register in clock clk_b captures a_q, from clock clk_a, with no synchronizer: its output is
        used by logic

  unused: a signal that is driven but never read, or not connected at all
    1. top.spare_in  [unused]  top.sv:6.24-6.32
        input port is never used (1 bit)
     - top.dbg [3:0]  [unused]  WAIVED  top.sv:10.49-10.52
        wire is driven but never used (4 bits)
        waiver: (* checkrtl_waive *) on the signal

Summary
  rule           violations   waived
  cdc                     1        0
  unused                  1        1
  total                   2        1
  no violation of: combloop, initonly, multidriven, rdc, undriven
==== end of checkrtl report ====
```

Each violation has its place (`module.signal [bits]`), its kind in brackets,
and the source location of the signal. A parameterised module is named
`fifo#(W=8,D=16)`. Yosys gets one warning for the run, with the number of
violations.

A reset is listed with its nature. An asynchronous reset is one in the
sensitivity list (or the asynchronous pin of a flip-flop cell); it is active
high when the flop reacts to its rising edge. A synchronous reset is the
signal a clocked block tests first, with a branch that only assigns
constants (`if (rst) q <= 0; else ...`), or the synchronous reset pin of a
flip-flop cell; a synchronous set or clear written that way is listed too.
The level is the one of the signal the designer wrote: `if (!rst_n)` is
`rst_n`, active low, looking through inverters of the same module.
A synchronous reset that is a root of the design (an input, gated or not) is
named by that root. One computed from registers (`if (start) cnt <= 0`) is a
clear of its own and is named where it is, `u_uart.tx.start`: it is not the
reset of the registers it is computed from.

A design has a handful of resets and can have a thousand such clears: past
eight, they are counted on one line, with the three largest.

A clock that still reaches its root without going through a register is that
clock, gated: the report counts its flops as "on a gated clock" and lists the
registers the enable is computed from (through the latch of a clock-gating
cell too). A clock that is a register output is a divided clock.

`-json <file>` writes the same content for scripts: `rules`, `summary` (the
counts, with the description of each rule), `clocks`, `resets` (name, `type`
`asynchronous` or `synchronous`, bits active high and low), `modules`, and
`findings`: one object per violation, waived or not, with rule, kind, module,
wire, range, source location, the attributes of the wire, and the text.

### Phases

The command always works in this order, and prints what each phase found.

1. **Build the design-level graph.** Connectivity of every module, what is
   observable from the top of the design (liveness), and the combinational
   dependencies, where a child instance stands as its own input-to-output
   dependencies.
2. **Combinational loop analysis.** The loops are found, reported (`combloop`),
   and annotated on the graph: every node on a loop carries the loop's id
   (`CombGraph::loop_of`), for the phases that follow.
3. **Clock and reset tracing.** The design is elaborated and every clock and
   reset is traced to its root: the clock domains with their flip-flop bits
   (on the clock itself, on a gated clock with the registers its enable is
   computed from, on a divided clock with the registers that divide it), the
   memory write ports, and the resets,
   asynchronous and synchronous, with their active level. The report at the
   end lists them.
4. **Checks.** Every rule that is enabled, then the report.

### What is left out by default

`-all` reports these too. Each has its own `kind` in the JSON output.

| Left out | Kind under `-all` | Why |
|---|---|---|
| An undriven signal that only feeds unused logic | `undriven_dead`, `initonly_dead` | It cannot corrupt a result. Frontends leave such logic behind, for example a comparison on a loop variable after the loop was unrolled. |
| A wire whose only drivers are combinational processes, with no reader | `unread_variable` | A variable written and then read inside one `always_comb` block has no reader in RTLIL, because the frontend substitutes the value at each read. On the test suite four out of five such wires are block-local intermediates. |
| Names the designer did not write | `unused` | `$` wires, locals of inlined functions (`f$func$...`), Surelog's `unnamed_object`, and `\arr[3]` when a flat `\arr` exists. |
| A reset crossing into a flop with no asynchronous reset, when the launching reset is not partial | `logic`, `single_flop` | When the launching reset also resets every other resettable flop (a design with one reset), nothing downstream is running while it is asserted. |
| Names containing `unused`, and wires marked `(* keep *)` | `unused` | The Verilator convention. A signal copied into such a name (`assign unused_x = x;`) counts as used. |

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

## Combinational loops

`CombGraph` holds one arc A -> B for "B depends on A with no clock edge in
between". Its nodes are the nets, plus helper nodes for logic whose
input-to-output pairs would be too many to list. It is built only when
`combloop` is enabled.

Where the arcs come from:

- **Internal cells**: Yosys's per-bit arcs (`kernel/celledges.h`), the source
  `check` uses. Bit 3 of an `$and` output depends on bit 3 of its inputs only,
  so `assign c = {c[2:0], d} & m;` is a chain, not a loop. A flip-flop
  contributes its asynchronous paths only.
- **Processes**: each assigned bit depends on the bit assigned to it and on
  every `switch` signal and `case` value guarding the assignment. An
  assignment overwritten later in the same branch, or by every branch of a
  full `switch`, does not count; without this the usual
  `n = q; if (en) n = q + 1;` would be fine but a default the frontend adds
  and then overrides would look like feedback. A sync rule on a clock edge is
  a register and contributes nothing.
- **Asynchronous controls**: a process with several edge-triggered rules is a
  flip-flop with an asynchronous reset or set
  (`always_ff @(posedge clk or negedge rst_n)`). Its outputs depend on those
  controls immediately, so a flop whose output gates its own reset is a loop.
  The controls are recognised the way `proc_arst` does: the body tests them
  first, in nested `if`s, possibly through `!rst_n` or `rst == 1'b1`. An edge
  the body does not test is taken as the clock.
- **Constants**: a shift or a mux whose amount or select is a constant, or a
  wire tied to one (`assign idx = 2;`), picks fixed input bits.
- **Instances**: the child's own input-to-output dependencies, computed
  children first, so a loop that closes through a combinational child is
  found and one through a registered child is not. An instance of a module
  that is not in the design has no arcs.

The search (`checks/comb_loop.cc`):

1. Delete, repeatedly, every node with no incoming arc left and every node
   with no outgoing arc left. Logic fed only from primary inputs, or only
   feeding primary outputs, cannot be on a loop.
2. What remains is the loops, plus any logic sitting between two loops.
3. The strongly connected components of the remainder are the loops.

A component whose arcs are all plain copies (`\q -> $0\q -> \q`) is how RTLIL
writes "keep the old value". That is a latch and is not reported. A latch
whose kept value goes through logic (`if (st) q[8*sel +: 8] = d;`) is
reported, as Yosys `check` does after `proc`.

The `tests/loop_*.sv` designs hold twenty loops and sixteen look-alikes,
grouped by how the loop closes (asynchronous controls, procedural code,
instances, bits of a vector), and run through both `read_uhdm` and
`read_verilog`.

Loops are found across the hierarchy: a child module is represented in its
parent by its own input-to-output dependencies, so a loop that closes through
any number of instances is found in the module where it closes, and a loop
that lies inside a module is reported there once, not per instance.

One loop is one finding, with one shortest cycle through it. A bus where every
bit has its own identical loop is one finding for the bus.

Three things to know when reading a finding:

- The loop is structural. A selector over a vector whose index is computed
  (not a constant, and not a wire tied to one) is taken to read every bit of
  the vector, including the one being assigned.
- A loop can exist before `proc` and not after. Reading an uninitialized local
  of a function (`r = r + x;`) makes the frontend feed a temporary into its own
  adder; `proc` then folds it away because the default value is `x`.
- On a module where one forward search per input bit would cost too much
  (input bits x arcs above 2e8), a child's dependencies are computed per input
  port instead, which can add arcs that are not there.

## Multiple drivers

The unit is the net, so a driver on `\arr[3]` and another on `\arr [15:12]`
collide when the two names are aliases. A net is reported once, at the signal
the drivers meet on: an output port, else a wire the designer wrote, else an
input port.

One driver is:

- one output bit of a cell;
- a process, however many of its assignments target the bit (a default plus
  conditional overrides, or an asynchronous reset next to the clocked update,
  is one always block driving one variable);
- a `connect` of a constant, where the same constant twice is still one
  (`wire a = 1'b1; assign a = 1'b1;`);
- the outside world, for one bit of a module input.

Not counted:

- an `initial` block, which gives a power-up value;
- tri-state drivers: `$tribuf`, `$_TBUF_`, a `$mux` with an all-`z` arm
  (`en ? v : 'z` before the `tribuf` pass), a constant `z`;
- a port of unknown direction or an inout port, of a cell or of the module.

So the findings are two always blocks assigning one variable, two continuous
assignments, two instance outputs tied together, a constant and a signal, or
the module driving one of its own inputs.

Yosys `check` reports the same nets, with two differences: it counts a
tri-state bus written as `en ? v : 'z` as a conflict, and it has a separate
message for a collision with a constant.

Two things to know:

- A loop variable shared by two always blocks (`integer k;` used in the `for`
  of both) is two processes writing one variable, and is reported.
- A variable with a declaration initializer that is also assigned in an
  `initial` block is reported: read_uhdm emits the initializer as a constant
  driver.

## Clock domain crossings

`cdc` reports a register that captures a signal launched from another clock
domain, unless the capture is a legal synchronizer.

This is a property of the design, not of a module: whether two clock pins of a
module are the same clock, and where a signal arriving on an input port was
launched, is decided by everything above and around the module. So the
analysis has two layers (`clock_domains.h`).

**Per module, once (`ModuleSeq`).** Its registers (every bit updated on a clock
edge, by a process or by a flip-flop cell) and the net that clocks each; its
memories; its child instances; and, for any net read as a clock, where it
comes from as far as the module can tell. In a process with several edges
(`@(posedge clk or negedge rst_n)`) the asynchronous controls are recognised
as for `combloop`, and the edge that is left is the clock.

**The design, elaborated (`DesignCdc`).** Every instance, by its path from a
top module, is analysed in its own context.

- *Clocks.* A clock is traced to the design's clock roots: back through
  gating logic, through a register when the clock is the output of one (a
  divided clock is synchronous to the clock that divides it), up through the
  port connections of the instances above, and down into the instances below.
  So two clock pins tied to one clock anywhere in the hierarchy are one
  domain, and a clock gated, divided or buffered in another module is still
  the domain it was derived from. A root that is only reached through a
  register, next to one reached without, is not the clock: the register
  computes an enable of the clock, and the clock of that register says where
  the enable comes from, not what clocks the flops (`clk_a` gated by an
  enable that a flop of `clk_b` computes is `clk_a`). When several roots
  remain, the one that also clocks something on its own is the clock and the
  others are its enables; if that does not single one out (a clock
  multiplexer), the set of roots is a domain of its own. The pass prints the
  domains it found.
- *Launch domains.* Every signal carries the domains of the registers whose
  outputs reach it through combinational logic, including whatever arrives on
  the instance's input ports from the rest of the design. A memory is storage
  too: what a read port returns is launched from the clock that writes it.
- *Crossings.* A register whose input carries another domain than its own.

**Legal synchronizers.**

- An instance of a synchronizer module: its name contains `_sync` (and not
  `fifo`, and it holds no memory: a synchronous FIFO or RAM is no
  synchronizer), or matches
  a pattern in the file given with `-sync-modules`. The file is a JSON list of
  names, or `{"synchronizers": [...]}`; `*` and `?` are wildcards; names are
  matched without the parameter suffix of a parameterized module. Nothing
  inside such an instance is reported.
- Flip-flops back to back with no combinational logic between them: the
  launching flop feeds a first flop of the receiving domain directly, and that
  one feeds nothing but a second flop of the receiving domain, directly. More
  stages are fine. "Directly" may cross any number of module ports, on both
  sides: a flop in one module and the two flops in another is legal, and so
  is a synchronizer whose stages are two instances of a flop module (the
  output of the first stage is followed out of its instance and into the
  next). An asynchronous reset on the flops, or an enable from the receiving
  domain, does not count as logic.

**Findings**, by `kind` in the JSON output. A finding sits on the capturing
register, in the module that declares it, and names the instance and the
launching register by its name in the design (`u_tx.q`). When the captured
signal carries several clocks, the register named is one of a clock that
crosses, not one of the capturing clock. The same crossing in several
instances of a module is one finding that says how many.

| Kind | Meaning |
|---|---|
| `single_flop` | Captured directly by one flop whose output is then used (by logic, an instance, an output port, another domain) instead of going to a second flop. |
| `logic` | Captured through combinational logic, as a condition, as an enable or reset of a flip-flop cell, or after a choice among sources. |
| `memory` | A memory written in one clock and read through a clocked port in another. |
| `qualified` | With `-all` only: a `single_flop` crossing whose register is enabled by a signal synchronized from the clock of the data; or a `logic` crossing (the read multiplexer of an asynchronous FIFO) into a register that holds its value and loads under conditions that are all of its own clock, one of them synchronized from the clock of the data. |
| `sync_enable` | The first flop of a synchronizer has a load enable (Golson, SNUG 2014): while it holds, a metastable value goes round through its own input. Synchronize every cycle and apply the enable after. |

What this means in practice:

- The inputs of a top module come from outside the design and have no domain,
  so a top-level input captured in two domains is not reported.
- Data that crosses with no synchronizer is not reported when the register
  that takes it is enabled by a signal synchronized from the clock of the
  data: the multi-cycle path formulation (a bus sent with a synchronized
  load pulse, a handshake, the storage of an asynchronous FIFO read under
  synchronized pointers). The enable may go through two registers of the
  capturing clock on the way (an edge detector, a state). `-all` shows these,
  as kind `qualified`. The structure shows that such an enable exists, not
  that the data is held until it arrives.
- Data read from a dual-clock RAM with no such enable is reported. It is safe
  by protocol, not by structure; waive it.
- A bus whose bits each go through their own two-flop synchronizer is legal
  here. Whether the bus is Gray-coded is not checked, and neither is
  reconvergence of separately synchronized signals.
- Asynchronous resets are not checked as crossings.
- A register whose clock cannot be identified (two edges, neither tested by
  the body) is left out; the pass prints how many.
- Every instance is analysed, so the cost grows with the elaborated design,
  not with the number of modules.

## Reset domain crossings

`rdc` is the reset counterpart of `cdc`, on the same elaborated design and
with the same machinery.

**Reset domains.** The reset domain of a flip-flop is the set of design-level
roots of its asynchronous reset or set. A reset is traced like a clock, back
through gating logic and through instances. At a register it continues from
that register's own asynchronous reset, so the output of a reset synchronizer
is still the reset it synchronizes; when the register has none, the trace
stops there, because a reset generated by synchronous logic is a source of
its own. A flop reset by `rst_a_n & rst_b_n` is in the domain
`{rst_a_n, rst_b_n}`.

**The crossing.** A signal launched by a flop of reset domain R changes
asynchronously to its clock whenever R asserts. A flop that R does not also
reset can then sample it mid-change. So `rdc` reports a register that
captures a signal launched under a reset that does not reset the register
itself, unless the capture is a legal synchronizer (the same two kinds as for
`cdc`).

**Registers with no reset.** A register with no asynchronous reset is in no
reset domain: it is data (the storage of a FIFO, a pipeline stage), and what
it holds after a reset is as good as what it captured. It is not reported as
the end of a crossing (`-all` shows it); instead it passes the reset domains
of what it captures on to whatever reads it, so `rst_a` flop → unreset flop →
`rst_b` flop is reported at the `rst_b` flop.

What is *not* a crossing:

- the capturing flop is reset by every reset of the launching flop
  (the same reset, or a superset such as `rst_a_n & rst_b_n`);
- the launching flop has no asynchronous reset;
- the capturing flop has no asynchronous reset, and the launching reset is
  not *partial*. A reset is partial when some other resettable flop of the
  design is not reset with it. In a design with one reset, everything that
  can be reset is, so a flop with none is not exposed; `-all` reports those
  too;
- the path already crosses clock domains. That is `cdc`'s finding, and a
  synchronizer that fixes it fixes both.

The findings have the kinds `single_flop` and `logic`, as for `cdc`.

## Reset synchronizers

An asynchronous reset may assert at any time, but it must be released
synchronously to the clock of the flops it resets. `rstsync` looks at where
the reset net of each flip-flop was launched, in terms of clock domains
(`checks/rstsync.cc`).

| Kind | Meaning |
|---|---|
| `unsynchronized` | The reset is generated by flops of another clock and reaches this flop without a reset synchronizer of its own clock. |
| `shared` | A reset from outside the design is used directly by flops of several clocks: it cannot be synchronous to all of them. |
| `external` | (`-all`) A reset from outside the design used directly in one clock domain. Fine when it is synchronized outside, which the rule cannot see. |

The flops of a reset synchronizer take the raw reset on purpose. They are
recognised by what they capture: a constant, or the output of another such
stage with the same clock and reset. Instances of a synchronizer module are
not looked into. There is one finding per reset and per pair of clock
domains, on the first flop concerned, with the number of bits involved.

## Latches

A variable that a combinational block assigns on some paths only keeps its
old value on the others, and synthesis builds a latch for it. `latch` reports
those bits (`checks/latch.cc`). The combinational graph already knows them
(`CombGraph::is_latch`): it is the same analysis that keeps "keep the old
value" from being reported as a combinational loop.

- A block written as `always_latch` says the latch is wanted. It is left out,
  and shown by `-all` as kind `intended`. `read_verilog` marks such a process;
  `read_uhdm` does not carry the mark yet, so through it an `always_latch`
  block is reported like the others.
- A `case` with no `default` whose items are every value of the selector
  (the 8 items of a 3-bit `case`, or fewer `casez` items whose don't-care
  bits cover the rest) assigns on every path: no latch. So does a
  `unique case` / `priority case` (`full_case`): the designer says the items
  cover everything, and synthesis takes it so.
- A latched variable that nothing observes is left out (shown by `-all`):
  typically the index of a `for` loop in an `always_comb`, which a frontend
  leaves behind as a wire once the loop is unrolled. `unused` reports it.
- Latch cells are not reported.

## Clock usage

The rules in `checks/clock_rules.cc` look at how the traced clocks are used.

**`rstclk`**: an asynchronous set or reset that is also used as a clock. A
reset is asserted for as long as it takes and released once; a clock toggles.
A signal that is both resets some flops on every edge while it clocks others,
which then sample what is in the middle of being reset: a design error.

| Kind | Meaning |
|---|---|
| `net` | In one module, the same net is the clock of a flop and the asynchronous set or reset of another. |
| `domain` | A clock of the design and an asynchronous reset of the design have the same root, wherever the flops are (a reset input wired to a clock pin levels below, through buffers or an inverter). |

One finding per net or root, on the first flop it resets, with the number of
flops on each side. Instances of a synchronizer module are not looked into.

**`clkdata`**: clocks and data that are mixed up.

| Kind | Meaning |
|---|---|
| `clock_as_data` | A register samples a signal that is used as a clock elsewhere in the same module. A register that divides its own output (`t <= ~t`, with `t` used as a clock) is not reported. |
| `data_as_clock` | A clock is computed from register outputs (`q1 & q2`) and has no root of its own. Unlike a divided clock, which is a register output taken as it is, it can glitch when the registers do not switch together. One finding per such clock, with the number of flip-flop bits it clocks. |

**`clkgate`**: a clock gated by a signal that no latch holds. `gclk = clk & en`
is only safe when `en` cannot change while `clk` is high; the standard gate
holds the enable in a latch that is transparent while the clock is low. The
rule walks back from each gated clock pin to the signals it is made from: the
clock (the one whose root is the domain of the flops); a latch output, or an
enable that goes through a latch inside a child module such as a clock-gating
cell, which is held; and a flip-flop output or anything else, which is a raw
enable and is reported (kind `no_latch`). One finding per gated clock net.

For the plain gate written in the module, `clk & en` or `clk | en`, the rule
also knows at which level of the clock the enable must not move (high for an
AND gate, low for an OR gate), and checks what holds it:

| Kind | What |
|---|---|
| `wrong_phase` | The latch is transparent at that very level: an AND gate with a latch that is open while the clock is high. The enable goes straight through when it must be held. |
| `latch_clock` | The latch is not controlled by the gated clock at all. |

A flip-flop of the same clock on the opposite edge (a falling-edge flop in
front of an AND gate) holds the enable as well as a latch does and is not
reported. The phase is read from `if (!clk) en_l = en;` and from `$dlatch`
cells, through inversions of the clock; a gate or a latch written any other
way gets the `no_latch` test only. Not checked: that the gate is forced on in
scan mode.

**`looppath`**: a clock or an asynchronous reset that goes through a
combinational loop. The loop analysis of phase 2 marks the nodes that sit on
a loop, and the tracing of phase 3 notes when the walk from a clock or reset
pin crosses one. One finding per clock or reset net, kind `clock` or `reset`.

## Reconvergence

A synchronizer makes a signal safe to sample, not on time: it settles after
two or three cycles, and which one depends on how the edges fall. Two signals
that left one clock domain together, went through two separate synchronizers,
and are combined again on the other side can arrive in different cycles.

The clock analysis remembers what comes out of every legal synchronizer (the
last flop of a back-to-back chain, or an output of a synchronizer module) and
carries that identity through combinational logic and module ports. `reconv`
reports a register that captures a function of two or more synchronized
signals from the same source domain (`checks/reconv.cc`).

Signals from different source domains are not a reconvergence. For a
synchronizer module, the source domain is the one other clock domain that
reaches its inputs. The tracking stops at registers, so a recombination after
a further register stage is not seen.

The bits of one bus count as one signal, and the finding names each signal
once. A synchronized reset flag (its launching register has an asynchronous
reset and a constant data input, so it only follows that reset) is not one of
the signals: what it is combined with does not matter while it is active, and
the reset rules cover its release. `-all` counts it.

**`cdcbus`** is the same problem inside one signal: the bits of a bus go
through a synchronizer each and are then looked at together (compared,
decoded, added). That is only safe when the bus changes one bit at a time,
which is what a Gray-coded pointer does. A bus whose launching registers
capture `(v >> 1) ^ v` (through any number of `if` or `case` branches, each
loading such a value, a constant or the register itself) holds a
Gray code and is not reported; `-all` shows it as kind `gray`. Any other
encoding that changes one bit at a time (a Gray pointer computed another way,
a one-hot token) is reported, and waived. A bus that is
synchronized bit by bit and merely passed on as a bus is not reported.

## Both clock edges (`clkedge`)

A module that clocks flip-flops on the rising edge and on the falling edge of
the same clock net (`checks/reset_rules.cc`). The paths between the two
groups have half a cycle, and a scan chain that goes through both needs
lock-up latches, or the falling-edge flip-flops first. One finding per module
and clock, on the first flip-flop of the smaller group, with the number of
bits on each edge.

A clock used on its falling edge only is fine, and so is a module whose
flip-flops are all on the falling edge next to a parent on the rising edge:
the rule looks at one module at a time, so a mix across the hierarchy is not
seen. Latches are not counted.

## Testability (`testability`)

Only with `-rule testability`. For every module, the signals that random
patterns have the hardest time setting, and the ones whose value shows least
at the outputs: the places where a test point pays most
(`checks/testability.cc`). An information measure, after Dussault (*A
testability measure*, 1978), Agrawal (*An information theoretic approach to
digital fault testing*, 1981) and Thearling and Abraham (*An easily computed
functional level testability measure*, ITC 1989).

- **Controllability** of a bit is the entropy of its value when the inputs of
  the module are random: `-p log2 p - (1-p) log2 (1-p)`, with `p` the
  probability that the bit is 1. It is 1 for a bit that is 0 and 1 equally
  often and close to 0 for the output of a wide comparison
  (`a == 16'hCAFE` is 1 once in 65536 patterns), or for a register that
  needs several such conditions at once.
- **Observability** of a bit is the share of its changes that reach an
  output of the module, along the best path: the product of the probability
  that each piece of logic on the way lets a change through (the other input
  of an AND at 1, a multiplexer that selects it, a comparison whose other
  bits already match).

The rule reports the `-testability-points` (default 3) lowest signals of each
module for each measure, kinds `controllability` and `observability`, on the
lowest bit of the signal and with the value. Only signals the designer wrote;
module inputs have no controllability to report and outputs no
observability. A constant, and a signal nothing observes at all, are left to
`stuck`, `unused` and `dead`. Signals at 1 are not listed, so a module where
everything is easy has no finding.

`-testability-measure scoap` ranks by SCOAP's counts instead (Goldstein,
1979): the least number of signals to set to bring the bit to 0 and to 1, and
to make a change of it show at an output. An input costs 1 and every cell
and every register on the way adds 1. The gate rules are extended to the
word-level operators: a comparison needs every pair of bits to agree, an
adder is a chain of full adders, a multiplexer needs its select, a branch of
a process needs its conditions; a multiplier or an ordered comparison is
counted as needing every input bit. Unlike the entropy measure it counts the
reset branch of a register, since that is how the register gets its first
value, and it shows sequential depth: the top bit of a 16-bit counter costs
some 200000. Whichever ranks, each finding gives both figures.

These are estimates, good for ranking the signals of a module and not as
absolute figures:

- signals are taken as independent, so reconvergent fanout is not modelled;
- a process is read as the mixture of its branches, weighted by the
  probability of each condition;
- a register passes on what it captures, iterated to a fixed point, with its
  asynchronous reset inactive; a synchronous reset is a condition like any
  other;
- the measure is local to the module: its inputs are random and its outputs
  observed, and so are the outputs and inputs of the instances in it.
  Arithmetic other than addition, memories and unknown cells give random
  outputs.

## Unreset control registers (`xctrl`)

After Sutherland, *I'm Still In Love With My X!* (DVCon 2013). Only with
`-rule xctrl`. A register with no reset and no power-up value is X until it
is first written. When it is data, the X shows. When it is a condition (the
select of an `if` or a `case` that decides what other registers capture, or
their enable), a simulator takes one branch as if the value were known, and
goes on with a definite value where the silicon has an unknown one. The rule
reports such a register (kind `unreset_control`) with the number of register
bits it decides, within its module. It cannot know that the register is
always written before it is used, which is why it is not a default rule.

## Case pragmas (`casepragma`)

After Cummings, *"full_case parallel_case", the Evil Twins of Verilog
Synthesis* (SNUG 1999) and its sequel on `unique` and `priority` (SNUG 2005).
These directives change what synthesis builds and not what a simulator does,
so a case that does not keep the promise gives gates that differ from the
simulation.

| Kind | What |
|---|---|
| `overlap` | The case is declared parallel (`parallel_case`, `unique`) and two items of different arms can match the same value. Synthesis drops the priority between them; simulation takes the first. |
| `not_full` | With `-all` only. The case is declared full (`full_case`, `priority`, `unique`), has no default, and some values of what it tests match no item. Synthesis makes them don't-cares; simulation keeps the old value or the assignment made before the case. |

`not_full` is left out by default because `unique case` on an opcode or a
state with no default is how much SystemVerilog is written (77 findings in
14 of this repository's tests, most of them one RISC-V core). A case declared
full that is full, and one declared parallel whose items are disjoint, are
not reported. Items that are not constants are not compared, and neither is
a case on more than 16 bits. A default the designer wrote as `default: y =
'x;` cannot be told from the don't-care arm the frontends add, and counts as
no default.

## Reset coding (`rstglitch`, `rstmix`, `rstenable`)

Three rules after Cummings, Mills and Golson, *Asynchronous & Synchronous
Reset Design Techniques - Part Deux* (SNUG 2003).

**`rstglitch`**: an asynchronous reset computed from two or more register
outputs of the module (`cnt == 9`, `a_q & b_q`). An asynchronous reset acts
on any pulse a flip-flop can see, and a decode of registers that do not
switch at the same instant makes such pulses. One register output, alone or
combined with inputs (a reset synchronizer and a test bypass), has one
changing input and is fine. One finding per set of registers (kind
`computed`), with the number of flip-flop bits it resets. The walk stays in
the module: a reset computed in one module from registers of another is not
seen.

**`rstmix`**: the same net resets some flip-flops of a module when it is high
and others when it is low (kind `polarity`): one group is in reset whenever
the other is not. `-all` also reports a net that is the asynchronous reset of
some flip-flops and a synchronous reset of others (kind `sync_and_async`),
which leave reset in different cycles; a design may mean that.

Kind `set_reset` (after Mills, *Yet Another Latch and Gotchas Paper*, SNUG
2012): a flip-flop with an asynchronous set and an asynchronous reset. The
only form synthesis takes, `if (!rstn) q <= 0; else if (!setn) q <= 1; else
q <= d;` in a block sensitive to the edges of both, does not simulate like
the flop it makes: when the reset is released while the set is still active,
no edge runs the block and `q` stays 0 until the next clock, where the real
flop goes to 1 at once. Two asynchronous resets to the same value are fine.

**`rststyle`** (only with `-rule rststyle`): reset styles mixed in one
module, on different signals (the same signal used two ways is `rstmix`).
Kind `sync_and_async`: some flip-flops have an asynchronous reset and others
a synchronous one. Kind `polarity`: some reset signals are active high and
others active low. One finding per module and kind, on the first flip-flop of
the smaller group, with the number of bits and the reset signals of each
group. Flip-flops with no reset are not counted. The paper's advice is to
choose one style and keep it; plenty of sound designs do not, and a
synchronous clear (`if (clear) cnt <= 0`) counts as a synchronous reset, so
the rule runs only when it is named.

**`rstenable`** (only with `-rule rstenable`): a register with no reset,
written in the clocked block of registers that have one.

    always_ff @(posedge clk or negedge rst_n)
        if (!rst_n) q1 <= '0;
        else begin q1 <= d; q2 <= q1; end

`q2` must hold its value while the reset is active, so the reset becomes its
enable: a multiplexer per bit, and the reset net on a data path. The fix is a
block of its own for the registers that are not reset. Kind `follower`. It is
a rule of style and area, and fires on sound designs (the read data of a
register bank is a common case), hence not a default rule. With a synchronous
reset it needs the block to reach the checker as a process; `read_uhdm`
lowers some of those blocks to multiplexers, and they are then not seen.

## Duplicate synchronizers (`cdcdup`)

After Golson, *Synchronization and Metastability* (SNUG 2014), figure 9. One
register output that goes through two synchronizers into the same clock has
two copies on the other side, and each synchronizer settles on its own: when
the signal changes near a clock edge, one copy can show the old value and the
other the new one for a cycle. Synchronize once and send the result to every
place that needs it. One finding per signal and receiving clock (kind
`duplicate`), on one of the synchronizers, naming another. The launching
register and the synchronizers must be in one module: a signal that leaves
its module and is synchronized in two others is not seen (through a port only
the name of its wire is known, and two bits of a bus are not one signal), and
neither are two synchronizer modules (`-sync-modules`) fed by the same signal.

## Crossing guidelines (`oneclock`, `cdcpulse`)

Two rules about how a design organises its crossings, after Cummings, *Clock
Domain Crossing (CDC) Design & Verification Techniques Using SystemVerilog*
(SNUG 2008). They report sound designs too, so neither runs unless it is
named with `-rule`.

**`oneclock`**: a module has one clock. The crossings are then at module
boundaries, where a synchronizer module or a FIFO takes them, and timing
analysis has one clock per module. A module below the top with registers in
two clocks or more is a finding (kind `module`, on a register of the clock
with the fewest bits), once per module. A module that only passes two clocks
to the modules below has no register of its own and is fine; so are the top
module and the synchronizer modules (`-sync-modules`), where two clocks are
meant to meet.

**`cdcpulse`**: a two-flop synchronizer passes a level, not an event. A value
held for one cycle of its own clock is sure to be seen only when that cycle
lasts 1.5 periods of the receiving clock (the three-edge rule); otherwise the
sender must hold it until it is acknowledged. With the periods of the
constraint file (`-sdc`), a legal synchronizer from a clock whose period is
less than 1.5 times the receiving clock's is a finding (kind `open_loop`)
when nothing at all is synchronized the other way between the two clocks.
What it cannot see: whether the signal is a pulse or a level that stays (a
configuration bit is reported like a strobe), and whether a signal coming
back is the acknowledge of this one. Clocks with no period in the file
(generated clocks) are not compared.

## X sources

An undriven signal is one source of `x` (the `undriven` rule). `xsource`
reports the others, the ones written in the RTL (`checks/xsource.cc`):

| Kind | Meaning |
|---|---|
| `assign` | A procedural assignment of `x` that survives to the end of its block: typically `default: y = 'x;`. An `x` that is overwritten on every path is not one. |
| `constant` | A continuous assignment of `x` (`assign y = 'x;`). |
| `cell` | An operator with a constant `x` operand (`sel ? a : 'x`). |

Simulation shows `x` there; synthesis picks 0 or 1 as it pleases, so the two
can disagree. Only signals that can reach something observable are reported
(`-all` lifts that), once per net, under the designer's own wire rather than
a port it is connected to. One finding per wire and kind, listing the bit
ranges when there are several.

## Stuck registers

`stuck` reports registers that cannot change (`checks/stuck.cc`):

| Kind | Meaning |
|---|---|
| `constant` | Every assignment to the register, reset included, gives it the same constant, and its initial value, if it has one, is that constant too. |
| `hold` | The register is only ever assigned its own value: it keeps whatever it starts with. |

A register that is assigned two different constants (a flag that is set and
cleared, or reset to 0 and later set to 1) changes, and is not reported. The
analysis is per bit, so the upper bits of a register wider than the values
it takes (an `int` holding a small enum) are reported. It is local to the
process or flip-flop cell: a register fed by a signal that is constant for
another reason is not found. Only registers that can reach something
observable are reported; `-all` lifts that.

## Port widths

`hierarchy` repairs a width mismatch on a port, with a warning, and the UHDM
frontend repairs some itself; by the time `checkrtl` runs, every connection
has the width of its port. `portwidth` recognises the shape of the repair
(`checks/portwidth.cc`):

| Kind | Meaning |
|---|---|
| `output` | The upper bits of an output port go to a nameless wire that nothing reads, and the lower bits are exactly one whole wire: the port is wider than the signal, and its upper bits are lost. |
| `input` | The upper bits of an input port are constant zeros (or copies of the sign bit of a signed signal), and the lower bits are exactly one whole wire. An explicit `{4'b0, n}` has the same shape and is reported too. |

A signal wider than its port is cut to its lower bits, which looks like an
ordinary part select and is not recognised; the bits cut off show up as
`unused` or `undriven` when nothing else uses or drives them.

## Tri-state drivers

`multidriven` leaves tri-state drivers alone: several of them on one net is a
bus. `tristate` looks at what they are doing there (`checks/tristate.cc`):

| Kind | Meaning |
|---|---|
| `contention` | A net has two or more tri-state drivers whose enables are not known to be exclusive. They are known to be when they are one signal and its inverse (`en` / `!en`), or one signal compared with different constants (`sel == 0`, `sel == 1`). Anything else is reported, with the enables. |
| `internal` | A tri-state driver on a net that is not a port of its module. |

A tri-state driver is a `$tribuf` / `$_TBUF_`, or the `$mux` with an all-`z`
arm that a frontend emits for `en ? value : 'z`. A `z` assigned inside an
always block is not recognised, and drivers in different module instances
that meet on a net of their parent are not compared.

## Combinational depth

`depth` measures, for every register and every output of a top module, the
longest combinational path that ends there, in levels (`checks/depth.cc`):

- one level per operator cell (`$add`, `$mux`, `$eq` ...), whatever its width;
- a chain of one associative operator (`a | b | c | d ...`: what a `case` item
  with many labels, or a wide condition, becomes) counts as the balanced tree
  synthesis makes of it: log2 of its number of operands, not one level each;
- one level per assignment under a condition in an always block, and one more
  for every level of nesting of that condition;
- nothing for a plain copy.

A path does not stop at a module boundary, so the measure is taken on the
design graph, not module by module: one node per net of every instance, the
combinational arcs of each instance, and an arc of no weight across every
port connection, both ways (parent net to child input, child output to parent
net). A module instantiated ten times is ten sets of nodes, because the same
register ends a different path in each. The longest path to every node is one
depth-first pass over that graph, from the register or top-level input that
launches a path to the register or top-level output that captures it. A latch
output starts a path; a combinational loop is cut. The cost is 13 bytes per
node of the elaborated design.

Paths longer than `-max-depth <n>` (default 40) are reported with the register
(or top-level input) the path starts at, by its name in the design, the port
it enters the instance on, and the named signals it goes through. The
registers of one instance that end a path from the same start are one
finding, on the deepest of them, with the others listed: they are one logic
cone seen from each of its registers. This is an
RTL estimate, not a timing analysis: a 64-bit adder and a 2-bit one are both
one level. Loops unrolled by the frontend (`while`, `for` with `break`) are
where the very long paths come from.

## Constraints (SDC)

`-sdc <file.sdc>` gives the checker the constraint file the design is
synthesized and timed with. The reader (`sdc.cc`) takes the commands as they
are usually written, one per line with `\` to continue, `[get_ports x]`,
`[get_pins u_a/x]`, `[get_nets ...]` and `{a b}` lists. It does not run Tcl:
no variables, loops or procedures. Commands it has no use for are counted and
skipped.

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
module with several instances is not applied (a warning says so); logic in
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
| `same_clock` | Two clocks the file declares asynchronous are one clock in the design. |
| `unknown_clock` | `set_clock_groups` names a clock the file does not define. |

Because the file is the reference, it also changes what the other rules see:

- the clock domains of the report carry the names of the constraints:
  `cpu_clk (pll_cpu_clk)`;
- `cdc` reports a crossing only between clocks the file declares
  asynchronous. Between two clocks it does not, there is nothing to
  synchronize as far as the constraints go; the pair is one
  `undeclared_crossing` instead of a `cdc` finding per register. A domain
  that is no clock of the file (`unconstrained`) keeps its `cdc` findings.

`set_clock_groups` follows SDC: clocks in different `-group`s of one command
are asynchronous to each other; with a single `-group`, its clocks are
asynchronous to every other clock.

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
`set_false_path` and `set_max_delay -datapath_only` between clocks are not
read yet: only `set_clock_groups` declares clocks asynchronous.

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

## State machines

`fsm` finds state registers by what they hold, not by their name: a register
of two bits or more that is only ever assigned constants (the states) or its
own value, and that the design compares with constants (`case (state)`, or
`state == S`). The next state may go through other variables on the way
(`state <= next_state`, with `next_state` set in an `always_comb`)
(`checks/fsm.cc`).

| Kind | Meaning |
|---|---|
| `unreachable` | A state is tested (a `case` item, or a comparison) but never assigned, and is not the reset or initial value: the logic for it is dead. |
| `unhandled` | A state is assigned but no `case` item tests it, and the `case` has no `default`, or an empty one. Only reported when every test of the state is a `case` item. |

Not recognised: one-hot machines written as `case (1'b1)`, state held in a
struct field or an array element, and a next state computed by arithmetic.

## Dead logic

`unused` reports signals nothing reads. `dead` reports the pieces of design
behind them (`checks/dead.cc`):

| Kind | Meaning |
|---|---|
| `instance` | An instance of a module of the design none of whose outputs can reach anything observable. Design-level: an output counts as used when it is used anywhere down the line, in any module. An instance of a module with no output at all (a checker) is not reported. |
| `case` | A `case` item that can never be taken, because an earlier item of the same `case` has the same value. |
| `constant` | With `-all`: a branch that can never be taken because the condition is a constant. Parameterised code is full of them on purpose. |

Branches in code a frontend generates (an inlined function) are not reported.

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

## Sweep over the repository's tests

```
cd test && python3 checkrtl_sweep.py --jobs 16     # writes build/checkrtl_sweep/
python3 checkrtl_sweep.py --report-only            # print the last run again
```

For each test it runs Surelog, `read_uhdm`, `hierarchy -check`, `checkrtl
-json` and Yosys `check`, then `flatten; proc; check` as a second opinion on
loops, without writing into the test directories. It then
compares each finding with the RTL source by text (is the identifier assigned,
is it named more than once, is it a loop variable) to rank findings for a
human, and records where `checkrtl` and `check` disagree.

Outputs: `results.tsv` (one line per test), `findings.jsonl` (one line per
finding, with the cross-check fields), `summary.txt`.

The sweep checks itself too. Every test directory has a `checkrtl.expected`:
the report `checkrtl` prints for that design. With `--strict`, a test whose
report differs fails, and the differences are written to
`build/checkrtl_sweep/deviations.txt`. Look at them; if the new reports are
right, record them, and if not, fix the code:

```
python3 checkrtl_sweep.py --strict                          # run and compare
python3 checkrtl_sweep.py --report-only --update-expected   # accept the last run
```

A change to the frontend that changes what a design looks like in RTLIL can
change a report: the same rule applies.

`.github/workflows/checkrtl.yml` runs the unit tests and then the sweep with
`--strict` on every push to main and on pull requests that touch the sources
or the tests. It fails when `checkrtl` crashes or times out on a design, when
a report is not the expected one, or when its loops or multiple drivers and
Yosys's differ on a test that `test/checkrtl_sweep_expected.txt` does not
list.

## Large cores

`test/checkrtl_cores.py` runs every rule on a few large designs, each with
its own directory under `test/checkrtl_cores/`: a `config.json` (top module,
file list, and optionally Surelog flags, a constraint file and a waiver
file) and the report the run must produce, `checkrtl.expected`. It prints
the wall-clock time and peak memory of Surelog and of the yosys run
(`read_uhdm`, `hierarchy`, `checkrtl -mt max`), and fails when a report is
not the expected one; `--update` records the new reports. The workflow
`checkrtl-cores.yml` runs it every night.

| Core | Surelog | read + check | Findings |
|---|---|---|---|
| OpenTitan Earlgrey, `top_earlgrey` (7,891 instances, 77,900 flip-flop bits), with `earlgrey.sdc` and `waivers.json` | 14 s, 1.7 GB | 41 s, 2.6 GB | 1,368, and 1,168 waived |
| BlackParrot, `bp_unicore` | 47 s, 7.7 GB | 64 s, 6.1 GB | 707 |

(32 threads, 2026-12-02.) The Earlgrey waiver file is an example of waivers
by source: ten waivers cover 1,168 findings (the data and the Gray-coded
pointers of the asynchronous FIFOs, static configuration registers, values
held by a handshake).
