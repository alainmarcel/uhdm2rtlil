// SV core: a bidirectional pad -- drives p with d when oe, else releases it
// (high impedance); q always reads the pad; act flags a non-zero drive.
module pad_sv (input  logic       oe,
               input  logic [7:0] d,
               inout  wire  [7:0] p,
               output logic [7:0] q,
               output logic       act);
  assign p = oe ? d : 8'bz;
  assign q = p ^ 8'h0f;
  assign act = oe & |d;
endmodule
