# checkrtl: An example report

[Back to the checkrtl README](../README.md)

A small module with a handful of things wrong, and what the checker says
about it with every rule on.

## The design

[`example_demo.sv`](example_demo.sv):

```systemverilog
module demo (input  logic        clk, rst_n, srst, en, tm,
             input  logic [15:0] a, b,
             input  logic [3:0]  sel,
             output logic [15:0] y,
             output logic        hit_o, half_o);
  logic        magic;          // 16-bit compare: 1 once in 65536 patterns
  logic [15:0] cnt, masked;
  logic        rare_q, div, gclk, neg_q, mode;
  logic [7:0]  spare;          // never read
  logic        floating;       // never driven

  assign magic  = (a == 16'hCAFE);
  assign masked = b + 16'd3;

  always_ff @(posedge clk or negedge rst_n)
    if (!rst_n) begin cnt <= '0; rare_q <= 1'b0; div <= 1'b0; end
    else begin
      if (en) cnt <= cnt + 16'd1;
      rare_q <= magic & (sel == 4'hF);
      div    <= ~div;
    end

  assign gclk = clk & en;                           // gate with no latch
  always_ff @(posedge gclk) spare <= a[7:0];
  always_ff @(posedge div)  half_o <= b[0];         // divided clock
  always_ff @(negedge clk)  neg_q <= a[1] ^ floating;   // other edge
  always_ff @(posedge clk)  if (srst) mode <= 1'b0; else mode <= neg_q;  // sync reset

  always_comb begin
    y = a ^ b;
    if (magic)  y = masked;
    if (rare_q) y = cnt;
    if (mode)   y[0] = 1'b1;
  end
  assign hit_o = magic;
endmodule
```

## The command

```
yosys -m build/checkrtl.so -p "read_verilog -sv example_demo.sv; hierarchy -top demo; checkrtl -rule all -testmode tm"
```

`-rule all` adds the rules the default leaves out (`rststyle`, `testability`,
`xctrl`, `oneclock` ...); `-testmode tm` says `tm` is 1 during scan test and
turns on the scan rules. The same report comes out through `read_uhdm`.

## The report

The report starts with the clocks and resets found, then lists the findings
by rule, then a table of counts. Each finding gives the signal, its kind
inside the rule, and where it is declared.

```
==== checkrtl report ====

Clocks: 1 domain, 29 flip-flop bits
  clk                          29 flip-flop bits (20 on the clock itself, 8 on a gated clock, 1 on a divided clock)
      divided clock from register div

Resets: 1 asynchronous, 1 synchronous
  rst_n                        18 flip-flop bits (asynchronous, active low)
  srst                         1 flip-flop bit (synchronous, active high)
  (no reset)                   10 flip-flop bits

Violations: 20

  clkedge: flip-flops on both edges of one clock in a module
    1. demo.neg_q  [both_edges]  example_demo.sv:8.35-8.40
        clock clk clocks 19 flip-flop bits on its rising edge and 1 on its falling edge: paths
        between the two groups have half a cycle, and a scan chain through both needs lock-up
        latches; this is the first of the smaller group

  clkgate: a clock gated by an enable that no latch holds, or that the wrong latch holds
    1. demo.spare [0]  [no_latch]  example_demo.sv:9.16-9.21
        8 flip-flop bits are clocked by gclk, a clock of domain clk gated by en with no latch to
        hold the enable; this is the first of them

  dftclk: a flip-flop clock that is not one input of the design in test mode: generated, gated or internal (only with -rule or -testmode)
    1. demo.half_o  [generated]  example_demo.sv:5.41-5.47
        1 flip-flop bit is clocked by a clock made by the register div: a tester cannot clock them
        from a pin, so they cannot go in a scan chain; this is the first of them. Give it a bypass
        in test mode, and name the test mode pin with -testmode
    2. demo.spare [0]  [gated]  example_demo.sv:9.16-9.21
        8 flip-flop bits are clocked by a clock that depends on several signals (clk, en): a tester
        cannot clock them from a pin, so they cannot go in a scan chain; this is the first of them.
        Give it a bypass in test mode, and name the test mode pin with -testmode

  dftscan: every register that cannot go in a scan chain as it is, with why: its clock or its asynchronous reset (only with -rule or -testmode)
    1. demo.half_o  [clock]  example_demo.sv:5.41-5.47
        register cannot go in a scan chain as it is: it is clocked by a clock made by the register
        div
    2. demo.spare [7:0]  [clock]  example_demo.sv:9.16-9.21
        register cannot go in a scan chain as it is: it is clocked by a clock that depends on
        several signals (clk, en)

  dftscore: the DFT score of the design and its lowest modules: scan rule offences, average controllability and observability (only with -rule or -testmode)
    1. demo.mode  [design]  example_demo.sv:8.42-8.46
        DFT score of the design: 68/100. Scan 0.66 (19 of 29 flip-flop bits have a clock and a reset
        a tester controls and capture no unknown value), average controllability 0.95, average
        observability 0.46, over 1 module; the 1 lowest are listed as kind module
    2. demo.mode  [module]  example_demo.sv:8.42-8.46
        rank 1 of 1, DFT score 68/100: 10 of 29 flip-flop bits are off scan (dftclk 9, dftrst 0,
        dftx 1); average controllability 0.95, average observability 0.46; 1 instance, the first is
        the top

  dftx: an unknown value that a flip-flop captures in test mode: a memory output, a black box output, an undriven net, an assigned x (only with -rule or -testmode)
    1. demo.neg_q  [undriven]  example_demo.sv:8.35-8.40
        1 flip-flop bit captures a value that depends on signal floating, which is unknown during
        test (it has no driver): an unknown captured in a scan chain masks faults and spoils a
        compacted response; this is the first of them. Bypass it in test mode, and name the test
        mode pin with -testmode

  rststyle: reset styles mixed in one module: asynchronous and synchronous, or active high and active low (only with -rule rststyle)
    1. demo.mode  [polarity]  example_demo.sv:8.42-8.46
        module has 1 flip-flop bit with an active-high reset (srst) and 18 with an active-low reset
        (rst_n): one style per module is easier to constrain, to verify and to test; this is the
        first of the smaller group
    2. demo.mode  [sync_and_async]  example_demo.sv:8.42-8.46
        module has 18 flip-flop bits with an asynchronous reset (rst_n) and 1 with a synchronous
        reset (srst): one style per module is easier to constrain, to verify and to test; this is
        the first of the smaller group

  testability: the least controllable and the least observable signals of a module (only with -rule testability)
    1. demo.cnt [0]  [observability]  example_demo.sv:7.16-7.19
        observability 7.2e-07: that is the share of its changes that reach an output of the module
        along the best path (SCOAP: 34 signals to set for one to show); one of the 3 least
        observable signals of the module
    2. demo.en  [observability]  example_demo.sv:1.52-1.54
        observability 4.8e-07: that is the share of its changes that reach an output of the module
        along the best path (SCOAP: 34 signals to set for one to show); one of the 3 least
        observable signals of the module
    3. demo.hit_o  [controllability]  example_demo.sv:5.34-5.39
        controllability 0.00027: with random inputs it is 1 with probability 1.5e-05, so random
        patterns rarely set it (SCOAP: 2 signals to set for a 0, 17 for a 1); one of the 3 least
        controllable signals of the module
    4. demo.magic  [controllability]  example_demo.sv:6.16-6.21
        controllability 0.00027: with random inputs it is 1 with probability 1.5e-05, so random
        patterns rarely set it (SCOAP: 2 signals to set for a 0, 17 for a 1); one of the 3 least
        controllable signals of the module
    5. demo.rare_q  [controllability]  example_demo.sv:8.16-8.22
        controllability 2e-05: with random inputs it is 1 with probability 9.5e-07, so random
        patterns rarely set it (SCOAP: 4 signals to set for a 0, 27 for a 1); one of the 3 least
        controllable signals of the module
    6. demo.sel [0]  [observability]  example_demo.sv:3.34-3.37
        observability 9.5e-07: that is the share of its changes that reach an output of the module
        along the best path (SCOAP: 29 signals to set for one to show); one of the 3 least
        observable signals of the module

  undriven: a signal that is read but has no driver
    1. demo.floating  [undriven]  example_demo.sv:10.16-10.24
        wire has no driver (1 bit); used by: port B[0] of cell $example_demo.sv:26$xor$13 ($xor)

  unused: a signal that is driven but never read, or not connected at all
    1. demo.spare [7:0]  [unused]  example_demo.sv:9.16-9.21
        wire is driven but never used (8 bits); driven by: process assignment target in clocked
        process $example_demo.sv:24$proc$10
    2. demo.tm  [unused]  example_demo.sv:1.56-1.58
        input port is never used (1 bit)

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
  no violation of: casepragma, cdc, cdcbus, cdcdup, cdcpulse, clkdata, combloop, connspec, dead,
  depth, dftlatch, dftpulse, dftrst, dfttri, fsm, initonly, latch, looppath, multidriven, oneclock,
  portwidth, power, rdc, reconv, rstclk, rstenable, rstglitch, rstmix, rstsync, stuck, tristate,
  xctrl, xsource
==== end of checkrtl report ====
```

## Reading it

- **`clkgate` and `dftclk` on `spare`**: `gclk = clk & en` has no latch to
  hold the enable, and in test nothing forces it open: `tm` is not used.
- **`dftclk` on `half_o`**: its clock is the register `div`, which a tester
  cannot drive from a pin.
- **`dftscan` on `half_o` and `spare`**: the same two causes, as the list of
  the registers that cannot go in a scan chain because of them.
- **`clkedge` on `neg_q`**: the one register on the falling edge of `clk`.
- **`rststyle` on `mode`**: the one register with a synchronous, active-high
  reset, in a module whose other registers use `rst_n`.
- **`undriven` and `dftx` on `floating`**: it has no driver, and `neg_q`
  captures it.
- **`testability`**: `magic` is a 16-bit comparison, 1 once in 65536 random
  patterns, and `rare_q` needs it together with a 4-bit match: the least
  controllable. `cnt`, `en` and `sel` show at an output only when one of
  those is 1: the least observable. Each line gives the entropy measure and
  the SCOAP count.
- **`dftscore`**: 68/100 for the design; with a single module the
  list of lowest modules is that module. Its 10 flip-flop bits off scan are
  the ones `dftclk` and `dftx` name.
- **`unused`**: `spare` is written and never read, and the test pin `tm` is
  not connected to anything.
