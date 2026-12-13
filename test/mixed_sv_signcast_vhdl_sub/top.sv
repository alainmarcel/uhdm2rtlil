// Signed / unsigned casts and a sign extension that is truncated again:
// each operand crosses the wrapper as a 10-bit sign-extended value.
module mixed_sv_signcast_vhdl_sub (input logic [7:0] a, b,
                                   output logic [7:0] d, output logic ov);
  logic signed [9:0] ax, bx;
  logic signed [7:0] dd;
  assign ax = 10'($signed(a));
  assign bx = $signed({{2{b[7]}}, b});
  ssub_core u (.a($unsigned(ax[7:0])), .b(8'(bx)), .d(dd), .ov(ov));
  assign d = $unsigned($signed(dd));
endmodule
