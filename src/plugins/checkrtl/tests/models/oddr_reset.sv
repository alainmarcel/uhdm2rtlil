// SPDX-FileCopyrightText: 2026 Chili.CHIPS*ba
//
// SPDX-License-Identifier: BSD-3-Clause
//
// the asynchronous reset of an ODDR computed from two registers
// without: none
// with:    rstglitch/computed

module t (
    input  logic clk,
    input  logic d,
    input  logic e,
    output logic y
);
  logic d_q, e_q;
  always_ff @(posedge clk) begin
    d_q <= d;
    e_q <= e;
  end
  ODDR #(.SRTYPE ("ASYNC")) u_oddr (
      .Q  (y),
      .C  (clk),
      .CE (1'b1),
      .D1 (d_q),
      .D2 (e_q),
      .R  (d_q & e_q),
      .S  (1'b0)
  );
endmodule
