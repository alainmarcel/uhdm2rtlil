// A PLL as a black box: its output clocks are derived from the clock
// declared on its input, as a timing tool derives them.
(* blackbox *)
module PLLE2_BASE (input CLKIN1, input RST, input CLKFBIN,
                   output CLKOUT0, output CLKOUT1, output CLKFBOUT, output LOCKED);
endmodule

module sdc_pll (input clk, input rst, input d, output logic q, output logic q1, output logic x);
  logic clk_pll, clk_pll1, fb;
  PLLE2_BASE u_pll (.CLKIN1(clk), .RST(rst), .CLKFBIN(fb),
                    .CLKOUT0(clk_pll), .CLKOUT1(clk_pll1), .CLKFBOUT(fb), .LOCKED());
  always_ff @(posedge clk_pll) q <= d;
  always_ff @(posedge clk_pll1) q1 <= d;
  always_ff @(posedge clk_pll1) x <= q;      // from one output clock to the other
endmodule
