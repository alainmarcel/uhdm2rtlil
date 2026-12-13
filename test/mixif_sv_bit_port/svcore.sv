// SV core: a rotate-and-add on plain 4-state vectors.
module rot_sv (input  logic [7:0] a, b,
               input  logic [2:0] n,
               output logic [7:0] y);
  assign y = ((a << n) | (a >> (8 - n))) + b;
endmodule
