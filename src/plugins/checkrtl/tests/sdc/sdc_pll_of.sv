// A PLL output clock, which the timing tool derives by itself, named in the
// constraints by its pin: get_clocks -of_objects [get_pins u_pll/CLKOUT0]
// (#1875).
(* blackbox *)
module PLLE2_BASE (input CLKIN1, input RST, input CLKFBIN,
                   output CLKOUT0, output CLKFBOUT, output LOCKED);
endmodule

module sdc_pll_of (input clk, input rst, input clk_b, input d, output logic q);
  logic clk_pll, fb, a_reg;
  (* ASYNC_REG = "TRUE" *) logic [1:0] sync_reg;
  PLLE2_BASE u_pll (.CLKIN1(clk), .RST(rst), .CLKFBIN(fb),
                    .CLKOUT0(clk_pll), .CLKFBOUT(fb), .LOCKED());
  always_ff @(posedge clk_pll) a_reg <= d;
  always_ff @(posedge clk_b) sync_reg <= {sync_reg[0], a_reg};
  assign q = sync_reg[1];
endmodule
