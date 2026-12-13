// An SV defparam reaches THROUGH a VHDL instance to the parameter of the SV
// module below it (u_v.u_s.W).  Non-standard across languages: Questa
// forbids defparam across the boundary and no tool documents one THROUGH
// a VHDL level; tested as the natural reading.
module mixxref_defparam_sv_under_vhdl (input  logic [7:0] a,
   output logic [7:0] y);
  vmid u_v (.a(a), .y(y));
  defparam u_v.u_s.W = 6;
endmodule
