// SPDX-FileCopyrightText: 2026 Chili.CHIPS*ba
//
// SPDX-License-Identifier: BSD-3-Clause
//
// a register of one clock of a BUFGMUX_CTRL, into its output clock with no synchronizer
// without: cdc/logic
// with:    cdc/logic

module t (
    input  logic clk_a,
    input  logic clk_m,
    input  logic sel,
    input  logic d,
    output logic y
);
  logic clk_t, a_q;
  BUFGMUX_CTRL u_mux (.I0 (clk_a), .I1 (clk_m), .S (sel), .O (clk_t));
  always_ff @(posedge clk_a) a_q <= d;
  always_ff @(posedge clk_t) y <= ~a_q;
endmodule
