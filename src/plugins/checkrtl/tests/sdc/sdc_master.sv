// A clock forwarded from one of the generated clocks of a clock multiplexer
// (-master_clock), as a GMII MAC forwards its GTX clock through an ODDR
// (#1878).
(* blackbox *)
module BUFGMUX_CTRL (input I0, input I1, input S, output O);
endmodule
(* blackbox *)
module ODDR (output Q, input C, input CE, input D1, input D2, input R, input S);
endmodule

module sdc_master (input clk_a, input clk_b, input sel, input d, output logic q, output gtxc);
  logic tx_clk;
  BUFGMUX_CTRL u_mux (.I0(clk_a), .I1(clk_b), .S(sel), .O(tx_clk));
  ODDR u_oddr (.Q(gtxc), .C(tx_clk), .CE(1'b1), .D1(1'b0), .D2(1'b1), .R(1'b0), .S(1'b0));
  always_ff @(posedge tx_clk) q <= d;
endmodule
