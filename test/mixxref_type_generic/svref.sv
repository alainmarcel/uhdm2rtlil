// The SV leaf: a 6-bit adder.
module add6_sv (input  logic [5:0] a, b,
                output logic [5:0] y);
  assign y = a + b;
endmodule

module ref_top (input  logic [5:0] a, b,
                output logic [5:0] y);
  add6_sv u_s (.a(a), .b(b), .y(y));
endmodule
