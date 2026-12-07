// An interface port's Low_conn is a NAMELESS ref_obj bound to the modport.
// The non-ANSI expression-port pass took it for an expression and fabricated
// an undriven 1-bit \unnamed_object wire per interface port (102 in tnoc's
// tnoc_router).  test_structural.ys asserts none is left.
interface fif #(parameter int C = 1);
  logic [C-1:0]   valid;
  logic [C-1:0]   ready;
  logic [4*C-1:0] flit;
  modport sender   (output valid, input ready, output flit);
  modport receiver (input valid, output ready, input flit);
endinterface

module conn (fif.receiver receiver_if, fif.sender sender_if);
  always_comb begin
    sender_if.valid   = receiver_if.valid;
    receiver_if.ready = sender_if.ready;
    sender_if.flit    = receiver_if.flit;
  end
endmodule

module dut (input logic a_v, input logic [3:0] a_d, input logic a_r,
            input logic [1:0] b_v, input logic [7:0] b_d, input logic [1:0] b_r,
            output logic a_ov, output logic [3:0] a_q, output logic a_or,
            output logic [1:0] b_ov, output logic [7:0] b_q, output logic [1:0] b_or);
  fif #(1) a_in(); fif #(1) a_out();
  fif #(2) b_in(); fif #(2) b_out();
  assign a_in.valid = a_v;  assign a_in.flit = a_d;  assign a_out.ready = a_r;
  assign b_in.valid = b_v;  assign b_in.flit = b_d;  assign b_out.ready = b_r;
  conn u_a (a_in, a_out);
  conn u_b (b_in, b_out);
  assign a_ov = a_out.valid; assign a_q = a_out.flit; assign a_or = a_in.ready;
  assign b_ov = b_out.valid; assign b_q = b_out.flit; assign b_or = b_in.ready;
endmodule
