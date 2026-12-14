// Two instances whose REAL parameter overrides differ only after the
// decimal point (#2054).  The paramod name used to encode the value as its
// integer part, so GAIN=3.25 and GAIN=3.4 shared ONE module and u2 computed
// with u1's value (int'(3.25*4) = 13 where int'(3.4*4) = 14).
module gain_sv #(parameter real GAIN = 1.0)
                (input  logic [7:0]  a,
                 output logic [11:0] y);
  localparam int K = int'(GAIN * 4.0);
  assign y = a * 4'(K);
endmodule

module top (input  logic [7:0]  a,
            output logic [11:0] y1,
            output logic [11:0] y2);
  gain_sv #(.GAIN(3.25)) u1 (.a(a), .y(y1));
  gain_sv #(.GAIN(3.4))  u2 (.a(a), .y(y2));
endmodule
