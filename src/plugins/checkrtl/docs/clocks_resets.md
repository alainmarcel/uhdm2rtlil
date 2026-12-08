# checkrtl: Clocks, resets and crossings

[Back to the checkrtl README](../README.md)

- [Clock domain crossings](#clock-domain-crossings)
- [Reset domain crossings](#reset-domain-crossings)
- [Reset synchronizers](#reset-synchronizers)
- [Clock usage](#clock-usage)
- [Reconvergence](#reconvergence)
- [Both clock edges (clkedge)](#both-clock-edges-clkedge)
- [Reset coding (rstglitch, rstmix, rstenable)](#reset-coding-rstglitch-rstmix-rstenable)
- [Unreset control registers (xctrl)](#unreset-control-registers-xctrl)
- [Duplicate synchronizers (cdcdup)](#duplicate-synchronizers-cdcdup)
- [Crossing guidelines (oneclock, cdcpulse)](#crossing-guidelines-oneclock-cdcpulse)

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
| `not_held` | A crossing that would be `qualified`, but a register the data comes from, in the same module, loads a new value on every cycle of its clock (no enable, and its own value is not one of the values it loads): the data is not held while the enable crosses. Reported without `-all`. |
| `sync_enable` | The first flop of a synchronizer has a load enable (Golson, SNUG 2014): while it holds, a metastable value goes round through its own input. Synchronize every cycle and apply the enable after. A synchronous reset is not a load enable, in the source or as the reset pin of a `$sdff` cell. |

What this means in practice:

- The inputs of a top module come from outside the design and have no domain,
  so a top-level input captured in two domains is not reported.
- The storage of an asynchronous FIFO is data of the clock that reads it,
  wherever it is registered: in the module of the FIFO or in the one that
  instantiates it, far from the pointers. A FIFO is known by its pointers:
  in one module, a register of each of two clocks that holds a Gray code (or
  is one bit) and goes, as it is, into a synchronizer of the other clock.
  Its storage is a memory written in one of the two clocks and read, with no
  clock, at an address held by registers of the other; or a register that
  loads under a condition the pointer of its clock also loads under and that
  nothing of its own clock reads (the word of a FIFO of depth 1, the data of
  a request / acknowledge handshake). The structure shows the pointers, not
  that the read side waits for them. `-all` shows these crossings.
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

### Clocks through vendor buffers

A black box cell whose module name is in the list of clock buffers is
followed: the clock behind it is the clock at its input, not a clock of its
own. A cell with several inputs (a gated buffer, a clock multiplexer) gives
its output all of them, as a multiplexer written in RTL does. The default
list has the buffers of the common FPGA libraries (`BUFG*`, `BUFH*`, `BUFR`,
`BUFIO`, `BUFMR*`, `IBUF`, `IBUFG*`, `IBUFDS*`, `CC_BUFG`, `SB_GB`, `DCCA`,
`DCC`, `CLKINT`, `CLKBUF*`); `-clock-buffers a,b*` replaces it, `none` empties
it. The cell has to be known as a black box with port directions (for
instance from `read_verilog -lib` of the vendor's cell library).

### Clocks made by a PLL

A black box cell whose module name is in the list of clock generators
(`PLLE2_*`, `MMCME2_*` and their `E3` / `E4` forms, `PLL_BASE`, `PLL_ADV`,
`DCM_SP`, `DCM_ADV`, `rPLL`, `PLLVR`, `EHXPLLL`, `SB_PLL40_*`, `CC_PLL*`,
`altpll`, `PLL`; `-clock-generators a,b*` replaces it, `none` empties it) makes
clocks: each of its outputs is a clock of its own. Its clock inputs are the
input pins with `CLK` in their name and no `FB` (`CLKIN1`, `CLKI`, `REFCLK`),
`PACKAGEPIN` and `I`; a reset or an enable of the cell is not part of the
clock.

With `-sdc`, a timing tool derives the output clocks of such a cell by
itself, so a constraint file does not declare them. Rule `sdc` does the same:
when a clock of the file is on a clock input of the cell, each clock output is
a clock of the constraints under its own name, the clock at the input is not
reported as clocking nothing (`not_a_clock`), and the outputs and the input
clock are synchronous to each other (no `undeclared_crossing`, no `cdc`
between them). A generator whose input has no clock of the file keeps its
`unconstrained` outputs.

### Marking an intended crossing

A register that captures one register of another clock, with no logic in
between, and carries `(* ASYNC_REG = "TRUE" *)` is recorded as waived instead
of reported: the mark FPGA tools use for the first flop of a synchronizer.
`-cdc-attr <name>` names another attribute, `-cdc-attr none` turns this off.
The mark does not cover logic that mixes clocks before the register (kind
`logic`): that stays a finding, as it is not something a mark can make safe.
Nor does it cover a marked register that is seen not to be the first flop of
a synchronizer: its output goes into logic, to another clock, to an enable,
or nowhere. The mark waives a crossing whose second stage the checker cannot
see (the output leaves the design, or enters an instance it does not follow).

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
`rst_b` flop is reported at the `rst_b` flop. That holds within one clock.
An unreset register that captures a signal of another clock is the first flop
of a clock synchronizer (or a crossing `cdc` reports): what settles there
settles whatever made the signal change, a reset included, so the reset
domain ends with it and nothing after the synchronizer is an `rdc` finding.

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
stage with the same clock and reset. The value is followed across module
boundaries, so a synchronizer whose stages are instances of a flop module,
with the constant tied at the instance two levels up, is recognised too.
Instances of a synchronizer module are not looked into. There is one finding
per reset and per pair of clock
domains, on the first flop concerned, with the number of bits involved.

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

## Reset coding (`rstglitch`, `rstmix`, `rstenable`)

Three rules after Cummings, Mills and Golson, *Asynchronous & Synchronous
Reset Design Techniques - Part Deux* (SNUG 2003).

**`rstglitch`**: an asynchronous reset computed from two or more register
outputs (`cnt == 9`, `a_q & b_q`). An asynchronous reset acts
on any pulse a flip-flop can see, and a decode of registers that do not
switch at the same instant makes such pulses. One register output, alone or
combined with inputs (a reset synchronizer and a test bypass), has one
changing input and is fine. One finding per set of registers (kind
`computed`), with the number of flip-flop bits it resets. The walk goes up
through the input ports of the module (a reset computed in the module above
for a cell that only has the flops); a reset computed from registers inside
an instance below is not seen.

Synthesis tools read the rule more strictly: any logic but a buffer or an
inverter on an asynchronous reset is reported (Vivado's LUTAR-1). `-all` adds
that reading as kind `gated`: a reset computed from one register output and
inputs of the design (`rst_n_sync | test_mode`), or from two or more inputs
(`arst_n & por_n`). It is sound when all but one of them are held while the
design runs. An input held by `-testmode` or by `set_case_analysis` is a
constant and does not count, so `-testmode test_mode=0` leaves only the
resets that really have two changing inputs.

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

What decides is a condition of the block that writes the register, or the
select of a multiplexer its data goes through. The operands of what it
captures (`acc <= acc + a_q`) do not decide.

Many designs reset their control registers and not their data registers, on
purpose: the X is allowed in data until a reset `valid` says the data is
good. There an unreset register that selects what another data register
captures (the operation of an ALU, the data held in a skid buffer) is not a
problem, and there are thousands of them. So the rule reports an unreset
register only when the X is taken by control:

- the register it decides has a reset (or a power-up value): a state, a flag;
- and that register does not capture under an enable computed from reset
  registers and inputs alone. In `if (vld_q) state <= op_q ? A : B;`, with
  `vld_q` reset, nothing is captured before `vld_q` says so: `op_q` is not
  reported. The enable is the `if` above the assignment in the clocked
  block, or the enable pin of a flip-flop cell after `proc` and `opt_dff`.

`-all` reports every unreset register that decides another, as before.

A design can also declare its data registers, which the rule then leaves
out of `unreset_control` whatever they decide:

```systemverilog
(* checkrtl_data *) logic [7:0] tdata_q;
```

or, for code that cannot be annotated, `-data <pattern>` (may be repeated):
a shell pattern on the register (`*_tdata_reg`), its module (`axis_register`),
`module.register`, or its design name (`u_rx.u_skid.tdata_q`).

With the scan rules every register with no reset is listed, data or not:
see [`dftnoreset`](dft.md).
A register that captures a constant at every clock edge with no enable
(`always_ff @(posedge clk) q <= '0`, a bit tied off) is left out: it is known
after the first edge.

A register can also be its own condition (kind `unreset_self`):

```systemverilog
assign stall = vld & we & ~rdy;
always_ff @(posedge clk) if (!stall) vld <= nxt;   // no reset
```

`vld` is X at power-up, so `stall` is X, and `vld` keeps an X whatever `nxt`
is: a 4-state simulator locks up and a 2-state one hides it. The rule reports
a register with no reset whose own value reaches the condition or the enable
of what it captures, through logic of its module. A register that only holds
its value (`if (en) q <= d`, with `en` computed from other signals) is data
and is not reported.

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
