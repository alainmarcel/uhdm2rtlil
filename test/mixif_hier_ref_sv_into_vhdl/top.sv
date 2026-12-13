// SystemVerilog reads an internal signal of a VHDL instance through a
// HIERARCHICAL REFERENCE (u.t) -- tool-specific (Questa allows it; most
// tools need SignalSpy / $nc_mirror or forbid it).
module mixif_hier_ref_sv_into_vhdl (input  logic [7:0] a, b,
                                    output logic [7:0] y, t);
  hcore u (.a(a), .b(b), .y(y));
  assign t = u.t;
endmodule
