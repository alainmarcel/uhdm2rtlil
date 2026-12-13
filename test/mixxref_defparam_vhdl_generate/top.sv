// An SV defparam names a VHDL GENERATE iteration in its path:
// u_v.g[2].u_s.W -- the VHDL label g(2) spelled with SV brackets.  Only
// that leaf changes; the other three keep W = 4.  Non-standard: Questa
// spells g(2) as g[2] in a Verilog path but forbids defparam across the
// boundary.
module mixxref_defparam_vhdl_generate (input  logic [31:0] a,
           output logic [31:0] y);
  vgen u_v (.a(a), .y(y));
  defparam u_v.g[2].u_s.W = 9;
endmodule
