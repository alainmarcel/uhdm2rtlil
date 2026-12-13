// The SV side: a core with an INTERNAL signal t, and (reference only) the
// same core with t brought out as a port.
module hcore_sv (input  logic [7:0] a, b,
                 output logic [7:0] y);
  logic [7:0] t;
  assign t = a ^ b;
  assign y = t + a;
endmodule

module href (input  logic [7:0] a, b,
             output logic [7:0] y, t);
  hcore_sv u (.a(a), .b(b), .y(y));
  assign t = a ^ b;
endmodule
