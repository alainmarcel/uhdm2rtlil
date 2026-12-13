// SV `logic signed` vectors bind to VHDL numeric_std SIGNED ports (and
// the signed product comes back into an SV signed vector).
module mixif_signed_sv_to_vhdl (input  logic signed [7:0]  a, b, c,
                                output logic signed [15:0] p,
                                output logic               lt);
  smac_mid u (.a(a), .b(b), .c(c), .p(p), .lt(lt));
endmodule
