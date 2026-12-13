// SV core: compares two unsigned words, reports lt/eq/gt and the max.
module cmp_core #(parameter int W = 8)
  (input  logic [W-1:0] a, b,
   output logic         lt, eq, gt,
   output logic [W-1:0] mx);
  assign lt = a < b;
  assign eq = a == b;
  assign gt = a > b;
  assign mx = (a > b) ? a : b;
endmodule
