// SV instantiates the VHDL entity with NO parameter override: the generic's
// own default (W = 5) sizes the ports.
module mixif_generic_default (input  logic [4:0] a, b,
                              output logic [4:0] s,
                              output logic       co);
  add_core u (.a(a), .b(b), .s(s), .co(co));
endmodule
