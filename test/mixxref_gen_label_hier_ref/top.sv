// SV reads the internal t of the SV leaf in iteration 2 of a VHDL
// for-generate: u_v.g[2].u_s.t -- the VHDL label g(2) spelled with SV
// brackets.  Tool-specific.
module mixxref_gen_label_hier_ref (input  logic [31:0] a,
                                   output logic [31:0] y,
                                   output logic [7:0]  t2);
  vgen u_v (.a(a), .y(y));
  assign t2 = u_v.g[2].u_s.t;
endmodule
