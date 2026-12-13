// SystemVerilog IMPORTS the VHDL package (Questa -mixedsvvh style) and
// sizes its own ports from the VHDL constant.
import cfg_pkg::*;

module mixif_vhdl_pkg_in_sv (input  logic [DW-1:0] a, b,
                             output logic [DW-1:0] y);
  kadd_core u (.a(a), .b(b), .y(y));
endmodule
