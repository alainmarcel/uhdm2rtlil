// SV core: a byte multiplier on 16-bit operands' halves.
module mul_sv (input  logic [15:0] d,
               output logic [15:0] y);
  assign y = d[15:8] * d[7:0];
endmodule
