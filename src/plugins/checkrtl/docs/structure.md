# checkrtl: Structural rules

[Back to the checkrtl README](../README.md)

- [Combinational loops](#combinational-loops)
- [Multiple drivers](#multiple-drivers)
- [Latches](#latches)
- [X sources](#x-sources)
- [Stuck registers](#stuck-registers)
- [Port widths](#port-widths)
- [Tri-state drivers](#tri-state-drivers)
- [Combinational depth](#combinational-depth)
- [State machines](#state-machines)
- [Dead logic](#dead-logic)
- [Case pragmas (casepragma)](#case-pragmas-casepragma)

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

A design read by the UHDM frontend does not need the guess. The frontend
marks every module it reads (`uhdm_ports_marked`) and lists, on each instance,
the ports whose connected signal had another width
(`uhdm_port_resized = "<port>:<width> ..."`). In such a module only the listed
ports are reported: an explicit `{4'b0, n}` or a cast has the width of its
port and is not a finding, and a signal wider than its port is reported too:

| Kind | Meaning |
|---|---|
| `truncated` | The signal is wider than the port: its upper bits do not reach an input port, or are not driven by an output port. Only with the marks of the UHDM frontend. |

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
| `unreachable` | Also: a state is assigned, but only in states the machine cannot reach from its reset or initial state. |
| `unhandled` | A state is assigned but no `case` item tests it, and the `case` has no `default`, or an empty one. Only reported when every test of the state is a `case` item. |
| `deadlock` | A state the machine can reach and never leaves: no transition goes to another state, only a reset gets out. A state already reported `unhandled` is not reported again. |
| `noreset` | The state register has no reset, asynchronous or synchronous, and no initial value: the machine starts in a state nobody chose. |

For the last three the transitions are worked out state by state: the
processes are evaluated with the register held at one state, taking the
matching item of every `case (state)` and the right branch of
`if (state == S)`, and every branch of any other test. The reset is set
aside: an asynchronous one, or the first test of the clocked block when one
of its branches only gives the register a constant (so `if (abort) state <=
IDLE; else ...` counts as a reset, as it does in the report of the resets).
What the reset gives is where the machine starts. When a next state cannot be
followed to constants, the machine gets none of the three.

A state that is meant to be final (a terminal error state that only a reset
clears) is a `deadlock` by this definition: waive it.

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
