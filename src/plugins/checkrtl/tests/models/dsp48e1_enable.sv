// SPDX-FileCopyrightText: 2026 Chili.CHIPS*ba
//
// SPDX-License-Identifier: BSD-3-Clause
//
// a clock enable of a DSP48E1 from another clock
// without: none
// with:    cdc/single_flop

module t (
    input  logic        clk_a,
    input  logic        clk_b,
    input  logic        ce,
    input  logic [29:0] a,
    input  logic [17:0] b,
    output logic [47:0] p
);
  logic ce_q;
  logic [29:0] a_q;
  logic [17:0] b_q;
  always_ff @(posedge clk_a) ce_q <= ce;
  always_ff @(posedge clk_b) begin
    a_q <= a;
    b_q <= b;
  end
  DSP48E1 u_dsp (
      .CLK (clk_b),
      .CEP (ce_q),
      .A   (a_q),
      .B   (b_q),
      .P   (p)
  );
endmodule
