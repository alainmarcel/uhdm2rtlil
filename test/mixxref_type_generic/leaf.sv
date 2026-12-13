// The SV leaf: a 6-bit adder.
module add6_sv (input  logic [5:0] a, b,
                output logic [5:0] y);
  assign y = a + b;
endmodule
