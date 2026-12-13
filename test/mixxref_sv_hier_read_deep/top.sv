// SV reads the internal signal t of the SV leaf THROUGH the VHDL level
// (u_v.u_s.t): a downward hierarchical reference crossing VHDL.
// Tool-specific (Questa); not portable.
module mixxref_sv_hier_read_deep (input  logic [7:0] a,
   output logic [7:0] y, t);
  vmid u_v (.a(a), .y(y));
  assign t = u_v.u_s.t;
endmodule
