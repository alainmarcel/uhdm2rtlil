// SV core: add or subtract with overflow flag (signed).
module addsub_core #(parameter int W = 8, parameter bit SUB_DEFAULT = 1'b0)
  (input  logic [W-1:0] a, b,
   input  logic         sub,
   output logic [W-1:0] r,
   output logic         ovf);
  logic [W-1:0] bb;
  assign bb  = (sub ^ SUB_DEFAULT) ? ~b : b;
  assign r   = a + bb + W'(sub ^ SUB_DEFAULT);
  assign ovf = (a[W-1] == bb[W-1]) && (r[W-1] != a[W-1]);
endmodule
