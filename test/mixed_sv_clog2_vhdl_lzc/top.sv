// The count width comes from $clog2 of the input width; the output is
// widened through an intermediate wire and truncated back.
module mixed_sv_clog2_vhdl_lzc #(parameter int W = 16, localparam int CW = $clog2(W) + 1)
  (input logic [W-1:0] x, output logic [CW-1:0] n);
  logic [CW+3:0] wide;
  logic [CW-1:0] nn;
  lzc_core u (.x(x), .n(nn));
  assign wide = {4'b0000, nn};
  assign n = wide[CW-1:0];
endmodule
