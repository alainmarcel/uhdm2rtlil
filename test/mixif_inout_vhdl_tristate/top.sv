// SV passes its own inout (a `tri` net) straight to the VHDL entity's
// INOUT port.
module mixif_inout_vhdl_tristate (input  logic       oe,
                                  input  logic [7:0] d,
                                  inout  tri   [7:0] p,
                                  output logic [7:0] q,
                                  output logic       act);
  pad_core u (.oe(oe), .d(d), .p(p), .q(q), .act(act));
endmodule
