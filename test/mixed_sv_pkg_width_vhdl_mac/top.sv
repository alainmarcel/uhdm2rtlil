// An SV package sizes every port, and the two generics are passed as
// package constants and a parameter computed from them.
package mac_cfg;
  localparam int DW = 5;
  localparam int GUARD = 2;
  localparam int ACCW = 2 * DW + GUARD;
endpackage

module mixed_sv_pkg_width_vhdl_mac import mac_cfg::*;
  (input logic clk, clr, en, input logic [DW-1:0] a, b,
   output logic [ACCW-1:0] acc);
  localparam int AW = $bits(acc);
  mac_core #(.AW(AW), .W(mac_cfg::DW)) u (.clk(clk), .clr(clr), .en(en),
                                          .a(a), .b(b), .acc(acc));
endmodule
