// Vivado-style names in the constraints: `u_clk/u_bufg/O` is a pin of a
// cell two levels down, and after `flatten` the cell is `u_clk.u_bufg`.
(* blackbox *)
module BUFG (input I, output O);
endmodule

module clkgen (input clk_in, output clk_out);
  BUFG u_bufg (.I(clk_in), .O(clk_out));
endmodule

module sdc_hier (input clk, input d, output logic q);
  logic gclk;
  clkgen u_clk (.clk_in(clk), .clk_out(gclk));
  always_ff @(posedge gclk) q <= d;
endmodule
