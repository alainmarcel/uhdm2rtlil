// Streaming operators: the word is byte-reversed and the byte reversal is
// undone, the result bit-reversed twice.
module mixed_sv_stream_vhdl_bswap (input logic [31:0] x, input logic half,
                                   output logic [31:0] y);
  logic [31:0] xb, xx, r, rr;
  assign xb = {<<8{x}};
  assign xx = {<<8{xb}};
  bswap_core u (.x(xx), .half(half), .y(r));
  assign rr = {<<{r}};
  assign y  = {<<{rr}};
endmodule
