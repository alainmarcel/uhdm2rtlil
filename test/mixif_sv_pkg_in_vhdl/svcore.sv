// The SV side: a package of constants and a core sized by it.
package sv_cfg_pkg;
  localparam int DW  = 6;
  localparam int KEY = 37;
endpackage

module kadd_sv import sv_cfg_pkg::*; (input  logic [DW-1:0] a, b,
                                      output logic [DW-1:0] y);
  assign y = a + b + DW'(KEY);
endmodule
