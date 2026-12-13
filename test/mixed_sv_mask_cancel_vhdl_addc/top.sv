// Constant tie-offs that cancel: the operands are XORed with a mask, the
// mask is removed again bit by bit in a generate loop, and the carry in is
// ANDed with an all-ones constant parameter.
module mixed_sv_mask_cancel_vhdl_addc #(parameter logic [7:0] MASK = 8'hA5,
                                        parameter logic ONE = 1'b1)
  (input logic [7:0] a, b, input logic ci, output logic [7:0] s, output logic co);
  logic [7:0] am, bm, au, bu;
  assign am = a ^ MASK;
  assign bm = ~(b ^ ~MASK);
  for (genvar i = 0; i < 8; i++) begin : g
    assign au[i] = am[i] ^ MASK[i];
    assign bu[i] = MASK[i] ? ~bm[i] : bm[i];
  end
  addc_core u (.a(au), .b(bu), .ci(ci & ONE), .s(s), .co(co));
endmodule
