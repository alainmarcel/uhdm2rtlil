// One 1-bit instance of the VHDL core per bit, built by a generate loop
// (high bits first); the bits are re-assembled into the bus.
module mixed_sv_bitinst_vhdl_mux2 (input logic s, input logic [9:0] a, b,
                                   output logic [9:0] y, m);
  for (genvar i = 9; i >= 0; i--) begin : bit_
    mux2_core #(.W(1)) u (.s(s), .a(a[i]), .b(b[i:i]), .y(y[i]), .m(m[i +: 1]));
  end
endmodule
