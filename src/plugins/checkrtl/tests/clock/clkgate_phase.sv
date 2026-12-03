// Clock gates and what holds their enable, after "How to Successfully Use
// Gated Clocking in an ASIC Design" (SNUG 2000).  An AND gate lets the clock
// through while it is high: the enable must not move then.
// good: AND gate, latch transparent while clk is low
module g_ok (input logic clk, en, d, output logic q);
  logic en_l; always_latch if (!clk) en_l = en;
  wire gclk = clk & en_l;
  always_ff @(posedge gclk) q <= d;
endmodule
// wrong phase: latch transparent while clk is HIGH, AND gate
module g_phase (input logic clk, en, d, output logic q);
  logic en_l; always_latch if (clk) en_l = en;
  wire gclk = clk & en_l;
  always_ff @(posedge gclk) q <= d;
endmodule
// latch on another clock
module g_other (input logic clk, clk2, en, d, output logic q);
  logic en_l; always_latch if (!clk2) en_l = en;
  wire gclk = clk & en_l;
  always_ff @(posedge gclk) q <= d;
endmodule
// OR gate needs a latch transparent while clk is high: this one is right
module g_or_ok (input logic clk, en_n, d, output logic q);
  logic en_l; always_latch if (clk) en_l = en_n;
  wire gclk = clk | en_l;
  always_ff @(posedge gclk) q <= d;
endmodule
// OR gate with the AND-style latch: wrong
module g_or_bad (input logic clk, en_n, d, output logic q);
  logic en_l; always_latch if (!clk) en_l = en_n;
  wire gclk = clk | en_l;
  always_ff @(posedge gclk) q <= d;
endmodule
// enable from a negedge flop, AND gate: glitch free too (a common alternative)
module g_negff (input logic clk, en, d, output logic q);
  logic en_n; always_ff @(negedge clk) en_n <= en;
  wire gclk = clk & en_n;
  always_ff @(posedge gclk) q <= d;
endmodule
// enable from a posedge flop: glitches
module g_posff (input logic clk, en, d, output logic q);
  logic en_p; always_ff @(posedge clk) en_p <= en;
  wire gclk = clk & en_p;
  always_ff @(posedge gclk) q <= d;
endmodule
module clkgate_phase (input logic clk, clk2, en, d, output logic [6:0] y);
  g_ok i1 (.q(y[0]), .*); g_phase i2 (.q(y[1]), .*); g_other i3 (.q(y[2]), .*);
  g_or_ok i4 (.q(y[3]), .en_n(en), .*); g_or_bad i5 (.q(y[4]), .en_n(en), .*);
  g_negff i6 (.q(y[5]), .*); g_posff i7 (.q(y[6]), .*);
endmodule
