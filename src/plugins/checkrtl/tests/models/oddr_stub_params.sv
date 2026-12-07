// checkrtl_models case: oddr_stub_params
//
// The declaration of ODDR the design read (as a vendor cell library gives it)
// has parameters the model does not: MSGON and XON, of simulation only.  An
// instance that sets them is still given the model, and its finding: a
// register of another clock into D1 (YosysHQ/yosys#6565).
(* blackbox *)
module ODDR #(
    parameter DDR_CLK_EDGE = "OPPOSITE_EDGE",
    parameter INIT = 1'b0,
    parameter SRTYPE = "SYNC",
    parameter MSGON = "TRUE",
    parameter XON = "TRUE"
) (output Q, input C, input CE, input D1, input D2, input R, input S);
endmodule

module t (input logic clk_a, input logic clk_b, input logic d, output logic q);
  logic a_q;
  always_ff @(posedge clk_a) a_q <= d;
  ODDR #(.SRTYPE ("SYNC"), .MSGON ("FALSE"), .XON ("FALSE")) u_oddr (
    .Q (q), .C (clk_b), .CE (1'b1), .D1 (a_q), .D2 (1'b0), .R (1'b0), .S (1'b0));
endmodule
