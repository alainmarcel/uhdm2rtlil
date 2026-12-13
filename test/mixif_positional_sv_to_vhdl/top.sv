// SV instantiates a VHDL entity with POSITIONAL parameter and port lists:
// they follow the VHDL generic / port declaration order.
module mixif_positional_sv_to_vhdl (input  logic [9:0] a, b,
                                    output logic [9:0] s,
                                    output logic       co);
  add_core #(10) u (a, b, s, co);
endmodule
