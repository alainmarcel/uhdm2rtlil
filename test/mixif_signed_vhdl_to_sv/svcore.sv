// SV core: signed multiply-add and a signed comparison on plain vectors.
module smac_sv (input  logic [7:0]  a, b, c,
                output logic [15:0] p,
                output logic        lt);
  assign p  = $signed(a) * $signed(b) + 16'($signed(c));
  assign lt = $signed(a) < $signed(b);
endmodule
