// An SV defparam targets the GENERIC of a VHDL entity instantiated
// directly below (u_k.K = 5).  NOT standard and tools disagree: Questa
// forbids it, Xcelium warns and keeps the default, Quartus synthesis
// applies it.  The test follows the applying reading.
module mixxref_defparam_vhdl_generic_direct (input  logic [7:0] a,
                                             output logic [7:0] y);
  kmul u_k (.a(a), .y(y));
  defparam u_k.K = 5;
endmodule
