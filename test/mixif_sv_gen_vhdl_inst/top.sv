// An SV generate loop instantiates the VHDL entity once per lane, with a
// generic computed from the genvar.
module mixif_sv_gen_vhdl_inst (input  logic [31:0] a, b,
                               output logic [31:0] y);
  for (genvar i = 0; i < 4; i++) begin : g
    rotadd_core #(.N(2 * i + 1)) u (.a(a[8*i +: 8]), .b(b[8*i +: 8]),
                                    .y(y[8*i +: 8]));
  end
endmodule
