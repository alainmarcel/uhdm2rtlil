// The select of a clock multiplexer, cut by the constraints through a pin
// filter (#1877).
(* blackbox *)
module BUFGMUX_CTRL (input I0, input I1, input S, output O);
endmodule

module sdc_cut_mux (input clk_a, input clk_b, input sel, input d, output logic q);
  logic sel_reg, clk;
  always_ff @(posedge clk_a) sel_reg <= sel;
  BUFGMUX_CTRL u_mux (.I0(clk_a), .I1(clk_b), .S(sel_reg), .O(clk));
  always_ff @(posedge clk) q <= d;
endmodule
