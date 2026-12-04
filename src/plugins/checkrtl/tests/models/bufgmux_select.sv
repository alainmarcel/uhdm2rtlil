// SPDX-FileCopyrightText: 2026 Chili.CHIPS*ba
//
// SPDX-License-Identifier: BSD-3-Clause
//
// the select of a clock mux from a third clock
// without: none
// with:    cdc/single_flop

module t (
    input  logic clk_a,
    input  logic clk_m,
    input  logic clk_c,
    input  logic sel,
    input  logic d,
    output logic y
);
  logic clk_t, sel_q, t_q;
  always_ff @(posedge clk_c) sel_q <= sel;
  BUFGMUX u_mux (.I0 (clk_a), .I1 (clk_m), .S (sel_q), .O (clk_t));
  always_ff @(posedge clk_t) begin
    t_q <= d;
    y   <= t_q;
  end
endmodule
