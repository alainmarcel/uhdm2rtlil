// SV core: min / max / absolute difference of two unsigned words.
module minmax_core #(parameter int W = 8)
  (input  logic [W-1:0] a, b,
   output logic [W-1:0] mn, mx, ad);
  assign mn = (a < b) ? a : b;
  assign mx = (a < b) ? b : a;
  assign ad = mx - mn;
endmodule
