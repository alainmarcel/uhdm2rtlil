// SPDX-FileCopyrightText: 2026 Chili.CHIPS*ba
//
// SPDX-License-Identifier: BSD-3-Clause
//
// EOS into one flop with no second stage
// without: none
// with:    cdc/single_flop

module t (
    input  logic clk,
    output logic y
);
  logic eos;
  logic eos_q;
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
    eos_q <= eos;
    y     <= ~y & eos_q;
  end
endmodule
