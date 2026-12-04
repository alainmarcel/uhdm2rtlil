// SPDX-FileCopyrightText: 2026 Chili.CHIPS*ba
//
// SPDX-License-Identifier: BSD-3-Clause
//
// the select of a BUFGMUX_CTRL from either of its clocks or from a third: allowed
// without: none
// with:    none

module t (
    input  logic       clk_a,
    input  logic       clk_m,
    input  logic       clk_c,
    input  logic       sel,
    input  logic [2:0] d,
    output logic [2:0] y
);
  logic [2:0] clk_t, clk_s, sel_q, t_q;
  assign clk_s = {clk_c, clk_m, clk_a};
  for (genvar i = 0; i < 3; i++) begin : g
    always_ff @(posedge clk_s[i]) sel_q[i] <= sel;
    BUFGMUX_CTRL u_mux (.I0 (clk_a), .I1 (clk_m), .S (sel_q[i]), .O (clk_t[i]));
    always_ff @(posedge clk_t[i]) begin
      t_q[i] <= d[i];
      y[i]   <= t_q[i];
    end
  end
endmodule
