// #1927: a guard on an element of a struct-array PARAMETER indexed by a
// for-loop variable (`if (Info[k].a)`).  The prune pre-pass of an always_comb
// tried to fold that guard before the unroll had bound `k`, and fabricated a
// 1-bit wire `k` (plus a $eq/$mux selection on it); with two such processes
// the wire was driven twice (otp_ctrl, `multidriven k`).
package p;
  typedef struct packed { logic a; logic b; logic [3:0] off; } info_t;
  parameter int N = 4;
  parameter info_t [N-1:0] Info = '{ '{a:1'b1, b:1'b0, off:4'd3}, '{a:1'b0, b:1'b1, off:4'd2},
                                     '{a:1'b0, b:1'b0, off:4'd1}, '{a:1'b1, b:1'b1, off:4'd0} };
endpackage
module dut import p::*; (input logic en1, en2, input logic [N-1:0][1:0] d,
                         output logic [N-1:0][1:0] x, y);
  always_comb begin
    x = d;
    if (en1) begin
      for (int k = 0; k < N; k++) begin
        if (Info[k].a) x[k] = 2'b11;
      end
    end
  end
  always_comb begin
    y = d;
    if (en2) begin
      for (int k = 0; k < N; k++) begin
        if (Info[k].b) y[k] = 2'b00;
      end
    end
  end
endmodule
