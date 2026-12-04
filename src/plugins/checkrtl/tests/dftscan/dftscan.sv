// Every flip-flop that cannot go in a scan chain as it is, one by one.
module leaf (input logic clk, rst_n, input logic [3:0] d, output logic [3:0] q);
  // the clock of this module is whatever the instance gives it
  always_ff @(posedge clk or negedge rst_n) if (!rst_n) q <= '0; else q <= d;
endmodule
module dftscan (
    input  logic       clk,
    input  logic       rst_n,
    input  logic       en,
    input  logic       clr,
    input  logic       tm,
    input  logic [3:0] d,
    output logic [3:0] a, b, c, e, f, g, h
);
  // fine: the clock and the reset are inputs of the design
  always_ff @(posedge clk or negedge rst_n) if (!rst_n) a <= '0; else a <= d;

  // clock: divided, no bypass
  logic div;
  always_ff @(posedge clk or negedge rst_n) if (!rst_n) div <= 1'b0; else div <= ~div;
  always_ff @(posedge div) b <= d;

  // reset: gated by an input
  wire soft_n = rst_n & ~clr;
  always_ff @(posedge clk or negedge soft_n) if (!soft_n) c <= '0; else c <= d;

  // clock and reset: gated clock, reset out of a synchronizer
  wire gclk = clk & en;
  logic [1:0] s;
  always_ff @(posedge clk or negedge rst_n) if (!rst_n) s <= '0; else s <= {s[0], 1'b1};
  always_ff @(posedge gclk or negedge s[1]) if (!s[1]) e <= '0; else e <= d;

  // fine in test mode: the divided clock is bypassed
  wire tclk = tm ? clk : div;
  always_ff @(posedge tclk) f <= d;

  // the same module twice: on the divided clock, and on the clock of the design
  leaf u_bad  (.clk(div), .rst_n, .d, .q(g));
  leaf u_good (.clk,      .rst_n, .d, .q(h));
endmodule
