// A clock multiplexer per port, with one generated clock per input on its
// output (#1859).
(* blackbox *)
module BUFGMUX_CTRL (input I0, input I1, input S, output O);
endmodule

module port (input clk_a, input clk_b, input sel, input d, output logic q);
  logic tx_clk;
  BUFGMUX_CTRL u_mux (.I0(clk_a), .I1(clk_b), .S(sel), .O(tx_clk));
  always_ff @(posedge tx_clk) q <= d;
endmodule

module sdc_mux_add (input clk_a, input clk_b1, input clk_b2, input sel1, input sel2, input d,
            output logic q1, output logic q2);
  port u_p1 (.clk_a(clk_a), .clk_b(clk_b1), .sel(sel1), .d(d), .q(q1));
  port u_p2 (.clk_a(clk_a), .clk_b(clk_b2), .sel(sel2), .d(d), .q(q2));
endmodule
