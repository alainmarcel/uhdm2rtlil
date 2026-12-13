// Four 2-bit instances of the VHDL core (an instance array) rebuild the
// 8-bit function; the second output is gathered in reverse slice order
// and put back in place.
module mixed_sv_inst_array_vhdl_nand (input logic [7:0] a, b,
                                      output logic [7:0] n, x);
  logic [3:0][1:0] nn, xr;
  bitop_core #(.W(2)) u [3:0] (.a(a), .b(b), .n(nn), .x({xr[0], xr[1], xr[2], xr[3]}));
  assign n = nn;
  assign x = {xr[0], xr[1], xr[2], xr[3]};
endmodule
