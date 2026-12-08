# checkrtl: Design for test

[Back to the checkrtl README](../README.md)

- [Scan test: clocks and resets (dftclk, dftrst)](#scan-test-clocks-and-resets-dftclk-dftrst)
- [Scan test: the registers off scan (dftscan)](#scan-test-the-registers-off-scan-dftscan)
- [Scan test: unknown values (dftx)](#scan-test-unknown-values-dftx)
- [Scan test: latches, tri-states, pulse generators (dftlatch, dfttri, dftpulse)](#scan-test-latches-tri-states-pulse-generators-dftlatch-dfttri-dftpulse)
- [DFT score (dftscore)](#dft-score-dftscore)
- [Testability (testability)](#testability-testability)

## Scan test: clocks and resets (`dftclk`, `dftrst`)

Only with `-rule dftclk` / `-rule dftrst`, or when `-testmode` is given
(`checks/dft.cc`). For scan test every flip-flop has to be clocked from a pin
of the design, and its asynchronous set / reset held off from one, while the
chains shift (Williams and Parker, *Design for testability: a survey*, 1982;
Abramovici, Breuer and Friedman, *Digital Systems Testing and Testable
Design*, 1990). Each clock and each asynchronous control is traced back to
where it starts, the way the clock and reset domains are found, and reported
when that is not one input of the design:

| kind | what |
|---|---|
| `generated` | made by a register: a divided clock, a reset that is the output of a flip-flop or of a reset synchronizer |
| `gated` | it also depends on other signals: an enable ANDed into the clock, a soft reset combined with the reset |
| `internal` | it starts somewhere that is not an input of the design: the output of a cell with no description, a net with no driver |
| `constant` | (`dftclk`) the clock is tied off, or test mode switches it off |

Designs deal with these by a test mode: a multiplexer that puts the test
clock in place of the divided one, a scan enable ORed into the enable of a
clock gate, a test reset in place of the synchronized one.
`-testmode <port>[=0|1]` gives the value of such a pin during test. It is a
case-analysis constant, propagated before anything is traced, so a bypass
that works makes the finding go away and what remains is what test mode does
not cover:

```
checkrtl -testmode scanmode_i -testmode scan_en=1
```

One finding per cause (the registers or the signals the clock or the reset
comes from), on the first flip-flop, with the number of flip-flop bits behind
it. Constants are kept per module, so the instances of a module that the mode
puts in different states are told apart first: a clock gate whose test enable
is the test pin in most instances and tied to 0 in one is analysed as two
modules, open in the first and still gating in the second. A multiplexer
whose two inputs are the same signal in test mode (an inverter bypassed for
scan, in front of a polarity select) is a wire: its select is not part of the
clock. The copies exist
only during the analysis (the design is the same afterwards) and are
reported under the module's own name. The same holds for the
`set_case_analysis` of a constraint file.

A constraint file is the description of one mode. When `-testmode` and a
`set_case_analysis` of the file given with `-sdc` hold the same signal at
different values (the functional constraints hold `scanmode_i` at 0), the
run stops with an error: the numbers of a design that is in two modes at once
mean nothing. Check test mode in a run of its own, without the functional
constraint file or with the one written for test.

## Scan test: the registers off scan (`dftscan`)

Only with `-rule dftscan`, or when `-testmode` is given (`checks/dft.cc`). `dftclk` and `dftrst` give one
finding per cause, on the first flip-flop behind it. `dftscan` gives the
list: one finding per register that cannot go in a scan chain as it is, with
the reason, for a script or a review that goes register by register.

| kind | what |
|---|---|
| `clock` | its clock is one `dftclk` reports |
| `reset` | its asynchronous set / reset is one `dftrst` reports |
| `clock_and_reset` | both |

```
1. top.e [3:0]  [clock_and_reset]  top.sv:13.33-13.34
    register cannot go in a scan chain as it is: it is clocked by a clock that depends on
    several signals (clk, en); it is also asynchronously reset by a signal made by the register
    s [1]
```

The causes are those of `dftclk` and `dftrst`, found the same way, so
`-testmode` removes the registers a bypass gives back. A register in a module
is reported once, with the instances it is off scan in: an instance of the
same module on a clock a tester controls is not counted. Without a test mode pin it lists every
register behind a clock gate, a divided clock or a synchronized reset, which
can be most of a design: the list is meant for what test mode does not cover.
Latches are `dftlatch`; a register that is on a chain and
captures an unknown value is `dftx`.

## Scan test: unknown values (`dftx`)

Only with `-rule dftx`, or when `-testmode` is given (`checks/dft.cc`). A scan
flip-flop that captures an `x` during test masks the faults seen with it and
spoils a compacted response (Bushnell and Agrawal, *Essentials of Electronic
Testing*, 2000; Wang, Wu and Wen, *VLSI Test Principles and Architectures*,
2006). The rule starts from the places whose value a pattern generator does
not know and follows each forward, through the combinational logic, to the
flip-flops that capture it:

| kind | source |
|---|---|
| `memory` | what a memory reads: its content is not set by scan |
| `blackbox` | an output of a cell the design only has a declaration of (an analog block, a hard macro) |
| `undriven` | a net with no driver |
| `assigned_x` | an `x` the RTL assigns (what `xsource` reports) |

The usual cure is a bypass in test mode: a multiplexer that takes the write
data, or a constant, in place of the read data. With `-testmode` the path
through the functional side is cut by the constant, so a register behind a
working bypass is no longer counted, and the finding goes away when none is
left.

One finding per source and per module, with the number of flip-flop bits it
reaches there. What leaves a module unknown is followed in the modules above
it, so a memory inside a wrapper is reported where its output is registered,
as `memory u_ram.mem`. The register a synchronous memory reads into counts as
part of the memory.

## Scan test: latches, tri-states, pulse generators (`dftlatch`, `dfttri`, `dftpulse`)

Only with `-rule`, or when `-testmode` is given (`checks/dft.cc`). The other
structures the classical scan design rules ask about (Williams and Parker,
1982; Abramovici, Breuer and Friedman, 1990):

| rule | what | why |
|---|---|---|
| `dftlatch` | a latch that holds data | it is not a scan cell: what it holds at capture is whatever went through it last, unless test mode makes it transparent |
| `dfttri` | a tri-state driver whose enable depends on registers | while a chain shifts the registers take arbitrary values: two drivers of a bus can be on together, and a pad can turn round against the tester |
| `dftpulse` | a clock or an asynchronous set / reset in whose logic one signal arrives by more than one path (`a & ~a_delayed`) | a pulse generator, or a glitch when the paths differ in delay: a tester cannot time it |

- `dftlatch` leaves out the latch of a clock gate (its value reaches a
  clock): `clkgate` and `dftclk` look at those. The clock is followed
  through the hierarchy, up and down, so the gate and the registers it
  clocks can be in sibling modules. It reports a latch written as
  `always_latch` too, which `latch` does not.
- `dfttri` names the registers the enable comes from, on the net the driver
  drives. An enable that comes straight from an input of the module is fine.
- `dftpulse` stops at registers and at latches, so the latch of a clock
  gate, which is clocked by the clock it gates, is not a second path.

`dftnoreset` lists every register with no reset and no power-up value. In
functional mode a data register may well have none (rule `xctrl` leaves
those alone); in test nothing is known of such a register before the scan
chains are loaded, and never when it is not on a chain, so what it feeds is
X in the patterns. All of them are listed, the ones declared as data with
`(* checkrtl_data *)` or `-data` included. A register that captures a
constant at every clock edge is left out.

With `-testmode` the constant is applied first: an enable forced off, or a
path cut by a bypass, does not count.

## DFT score (`dftscore`)

Only with `-rule dftscore`, or when `-testmode` is given (`checks/dft.cc`).
One number for how ready for test the design is, and the modules to look at
first.

Per module, three figures between 0 and 1:

| figure | what |
|---|---|
| scan | the share of its flip-flop bits that no scan rule (`dftclk`, `dftrst`, `dftx`) objects to |
| controllability | the entropy measure of [`testability`](#testability-testability), averaged over the signals of the module |
| observability | the same for observability |

```
score = 100 * (scan / 2 + controllability / 4 + observability / 4)
```

Half of the score is what stops scan from working at all, half is how hard
the logic is to test once it does. The score of the design is the same
formula on the figures of all its modules, each instance counted: scan
weighted by flip-flop bits, the two averages by signal bits.

The rule gives one finding of kind `design` on the top module:

```
DFT score of the design: 71/100. Scan 0.47 (7 of 15 flip-flop bits have a clock and a reset a
tester controls and capture no unknown value), average controllability 0.96, average
observability 0.92, over 10 modules; the 5 lowest are listed as kind module
```

and one of kind `module` for each of the `-dftscore-modules` (default 5)
lowest modules, with its rank, what costs it its points and where it is:

```
rank 1 of 10, DFT score 48/100: 1 of 1 flip-flop bits are off scan (dftclk 1, dftrst 0, dftx 0);
average controllability 1.00, average observability 0.92; 1 instance, the first is u4
```

The scan rules run for the score whether or not they are enabled
themselves; name them (or give `-testmode`) to see the findings behind the
counts. With `-testmode` the score is that of the design in test mode: a
bypass that works gives its flip-flops back. A module's figures are its own:
the flip-flops and signals of the instances below it count in their modules.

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
