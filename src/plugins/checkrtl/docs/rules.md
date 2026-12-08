# checkrtl: Rules and options

[Back to the checkrtl README](../README.md)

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
| `dftclk` | A flip-flop clock a tester does not control from one input of the design: generated, gated, internal, or constant in test mode. Only with `-rule` or `-testmode`. |
| `dftrst` | The same for an asynchronous set / reset. Only with `-rule` or `-testmode`. |
| `dftx` | An unknown value that a flip-flop captures in test: a memory output, a black box output, an undriven net, an assigned `x`. Only with `-rule` or `-testmode`. |
| `dftlatch` | A latch that holds data: not a scan cell. Only with `-rule` or `-testmode`. |
| `dfttri` | A tri-state driver whose enable depends on registers: contention while a scan chain shifts. Only with `-rule` or `-testmode`. |
| `dftpulse` | A clock or an asynchronous reset in whose logic a signal arrives by more than one path: a pulse generator. Only with `-rule` or `-testmode`. |
| `dftnoreset` | A register with no reset and no power-up value, data registers included: unknown until it is written. Only with `-rule` or `-testmode`. |
| `dftscan` | Every register that cannot go in a scan chain as it is, one finding each, with why: its clock or its asynchronous set / reset. Only with `-rule` or `-testmode`. |
| `dftscore` | The DFT score of the design (0 to 100) and its lowest modules: scan rule offences, average controllability and observability. Only with `-rule` or `-testmode`. |
| `testability` | The least controllable and the least observable signals of every module. Only with `-rule testability`. |
| `xctrl` | A register with no reset that decides what a reset register captures, or what it captures itself. Only with `-rule xctrl`. |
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
| `fsm` | A state that is unreachable, unhandled or never left; a state machine with no reset. |
| `dead` | An instance or a case item that can have no effect. |
| `casepragma` | A case declared full or parallel (`full_case`, `parallel_case`, `unique`, `priority`) that is not. |
| `connspec` | A connection required or forbidden by the `-connections` file. |
| `power` | An output of a switchable power domain used with no isolation cell. |
| `sdc` | The design does not match its constraint file (`-sdc`), which is the reference: clocks, generated clocks, clock groups, case analysis. Only with `-sdc`. |

Options (`help checkrtl` prints the same list):

| Option | Effect |
|---|---|
| `-rule <id>` | Run only this rule. Repeatable, also with the groups below. Default: all rules. |
| `-rule all` | Run every rule, including the ones marked "only with `-rule`" that the default leaves out. |
| `-rule structure` | Run the rules on signals and logic: `undriven`, `initonly`, `unused`, `combloop`, `multidriven`, `latch`, `xsource`, `stuck`, `portwidth`, `tristate`, `depth`, `fsm`, `dead`, `casepragma`, `connspec`, `power`. |
| `-rule clocks` | Run the rules on clocks, resets and crossings: `cdc`, `rdc`, `rstsync`, `clkdata`, `rstclk`, `rstglitch`, `rstmix`, `clkedge`, `clkgate`, `looppath`, `reconv`, `cdcbus`, `cdcdup`, and `sdc` with `-sdc`. |
| `-rule dft` | Run the scan rules and the score: `dftclk`, `dftrst`, `dftx`, `dftlatch`, `dfttri`, `dftpulse`, `dftnoreset`, `dftscan`, `dftscore`. |
| `-public` | Report only wires with a public name (skip `$` wires). |
| `-all` | Also report what the rules leave out by default; see below. |
| `-connections <file.json>` | For `connspec`: the connections the design must or must not have. |
| `-power <file.json>` | For `power`: the power domains and the isolation cell modules. |
| `-clock-buffers <list>` | The black box cells a clock goes through (default: the buffers of the common FPGA libraries). See [Clocks](clocks_resets.md#clocks-through-vendor-buffers). |
| `-clock-generators <list>` | The black box cells that make clocks (default: the PLLs and clock managers of the common FPGA libraries). See [Clocks](clocks_resets.md#clocks-made-by-a-pll). |
| `-data <pattern>` | Registers that are data: no reset on purpose. `xctrl` does not report them as `unreset_control`. A shell pattern on the register, its module, `module.register` or its design name; may be repeated. In the RTL: `(* checkrtl_data *)`. See [Unreset control registers](clocks_resets.md#unreset-control-registers-xctrl). |
| `-cdc-attr <name>` | The attribute that marks a register as an intended clock crossing (default `ASYNC_REG`; `none` for none). See [Clock domain crossings](clocks_resets.md#clock-domain-crossings). |
| `-testmode <port>[=0\|1]` | A pin held at a value during test (default 1); may be repeated. Propagated as a constant, like `set_case_analysis`, and turns on the scan rules (`dftclk`, `dftrst`, `dftx`, `dftlatch`, `dfttri`, `dftpulse`, `dftnoreset`, `dftscan`) and `dftscore`. |
| `-dftscore-modules <n>` | For `dftscore`: list the `<n>` lowest modules (default 5). |
| `-testability-measure entropy\|scoap` | For `testability`: what the signals are ranked by (default `entropy`). |
| `-testability-points <n>` | For `testability`: report the `<n>` lowest signals of each module for each measure (default 3). |
| `-max-depth <n>` | For `depth`: report combinational paths of more than `<n>` levels (default 40). |
| `-sdc <file.sdc>` | The constraint file of the design: `set_case_analysis` gives the mode it is analysed in, the clocks are what rule `sdc` checks. See [Constraints](inputs.md#constraints-sdc). |
| `-mt <n>` | Use up to `<n>` threads (0 to 512, or `max`; default 1), like the Surelog option of the same name. See [Runtime and memory](internals.md#runtime-and-memory). |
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
        from a_q  top.sv:14.17-14.20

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

Each rule of `summary` and each finding has a `severity`, for a tool that
sorts or filters the findings; the printed report does not use it.

| Severity | Meaning | Rules |
|---|---|---|
| `error` | The design does not do what is written, or a simulator and the gates can disagree. | `undriven`, `multidriven`, `combloop`, `latch`, `cdc`, `rdc`, `rstsync`, `reconv`, `cdcbus`, `cdcpulse`, `clkgate`, `looppath`, `rstclk`, `rstglitch`, `tristate`, `casepragma`, `connspec`, `power`, `sdc` |
| `warning` | A likely mistake, or a risk. | Every other rule |
| `info` | A measure, not a defect. | `testability`, `dftscore` |

`checkrtl` returns to Yosys normally whether there are findings or not; the
script fails only with `-assert` or a wrong `-expect`.

The location on the first line of a violation is where its signal is declared.
A `cdc` or `rdc` violation sits on the capturing register, so it has a second
one: the line `from <register>  <file>:<line>` says where the launching
register or memory is declared (`source_src` in the JSON output; empty when
the netlist carries no location for it).

The JSON output has a third location, `register_src`, for the findings of the
rules on clocks and resets whose signal is a register: where the register is
written, the clocked block (`always_ff`) or the flip-flop cell. It is empty
when the signal is not a register. Two tools that report the same crossing
agree on that location more often than on the declaration.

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
| An asynchronous reset computed from one register output and inputs of the design, or from inputs only | `gated` (rule `rstglitch`) | A reset synchronizer with a test bypass has one changing input while the design runs. Synthesis tools report any logic on the reset. |
| Names containing `unused`, and wires marked `(* keep *)` | `unused` | The Verilator convention. A signal copied into such a name (`assign unused_x = x;`) counts as used. |
