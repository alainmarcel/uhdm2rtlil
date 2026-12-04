// SPDX-FileCopyrightText: 2026 Chili.CHIPS*ba
//
// SPDX-License-Identifier: BSD-3-Clause
//
// EOS through two flops: no finding
// without: none
// with:    none

module t (
    input  logic clk,
    output logic y
);
  logic eos;
  logic eos_q, eos_qq;
  STARTUPE2 u_startup (
      .EOS       (eos),
      .CLK       (1'b0),
      .GSR       (1'b0),
      .GTS       (1'b0),
      .KEYCLEARB (1'b1),
      .PACK      (1'b0),
      .USRCCLKO  (1'b0),
      .USRCCLKTS (1'b0),
      .USRDONEO  (1'b1),
      .USRDONETS (1'b1)
  );
  always_ff @(posedge clk) begin
    eos_q  <= eos;
    eos_qq <= eos_q;
    y      <= ~y & eos_qq;
  end
endmodule
