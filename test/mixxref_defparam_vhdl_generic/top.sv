// An SV defparam targets the GENERIC of a VHDL entity instantiated one SV
// level down (u_m.u_k.K = 5).  NOT standard and tools disagree: Questa
// forbids a defparam onto a generic, Xcelium warns and keeps the default,
// Quartus synthesis applies it.  The test follows the applying reading.
module kmid (input  logic [7:0] a,
   output logic [7:0] y);
  kmul u_k (.a(a), .y(y));
endmodule

module mixxref_defparam_vhdl_generic (input  logic [7:0] a,
   output logic [7:0] y);
  kmid u_m (.a(a), .y(y));
  defparam u_m.u_k.K = 5;
endmodule
