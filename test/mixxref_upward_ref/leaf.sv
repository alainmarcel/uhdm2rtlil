// The SV leaf, instantiated from VHDL, reads its configuration through an
// UPWARD hierarchical reference to the SV top's signal `mode`
// (mixxref_upward_ref.mode).  Non-standard across languages.
module up_sv (input  logic [7:0] a,
              output logic [7:0] y);
  assign y = mixxref_upward_ref.mode ? a + 8'd9 : a ^ 8'h96;
endmodule
