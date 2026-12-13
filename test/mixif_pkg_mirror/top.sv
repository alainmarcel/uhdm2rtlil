// The SV top sizes its ports from the mirrored SV package, the VHDL core
// from the VHDL package; the two must agree.
module mixif_pkg_mirror import cfg_mirror_pkg::*; (input  logic [DW-1:0] a, b,
                                                   output logic [DW-1:0] y);
  kadd_core u (.a(a), .b(b), .y(y));
endmodule
