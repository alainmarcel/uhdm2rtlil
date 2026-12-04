// SPDX-FileCopyrightText: 2026 Chili.CHIPS*ba
//
// SPDX-License-Identifier: BSD-3-Clause
//
// checkrtl_model: data or enable from another clock; an asynchronous set or reset made in logic
//
// ODDR in plain RTL for checkrtl. With it instead
// of a black box, the checker sees that C samples D1, D2 and CE, and that R and
// S are asynchronous unless SRTYPE is "SYNC".
//
// D2 is sampled on the rising edge too, as in "SAME_EDGE"; the falling edge of
// "OPPOSITE_EDGE", the IS_*_INVERTED parameters and the timing of Q are not
// modeled: they change the edge, not the clock.

module ODDR #(
    parameter DDR_CLK_EDGE = "OPPOSITE_EDGE",
    parameter INIT = 1'b0,
    parameter IS_C_INVERTED = 1'b0,
    parameter IS_D1_INVERTED = 1'b0,
    parameter IS_D2_INVERTED = 1'b0,
    parameter SRTYPE = "SYNC"
) (
    output logic Q,
    input  logic C,
    input  logic CE,
    input  logic D1,
    input  logic D2,
    input  logic R,
    input  logic S
);

  // one copy of the two flops for R and one for S: read_slang takes one
  // asynchronous reset per flop
  logic [1:0] r_q, s_q;

  if (SRTYPE == "ASYNC") begin : g_async
    always_ff @(posedge C or posedge R) begin
      if (R) r_q <= 2'b00;
      else if (CE) r_q <= {D2, D1};
    end
    always_ff @(posedge C or posedge S) begin
      if (S) s_q <= 2'b11;
      else if (CE) s_q <= {D2, D1};
    end
  end
  else begin : g_sync
    always_ff @(posedge C) begin
      if (R) r_q <= 2'b00;
      else if (CE) r_q <= {D2, D1};
      if (S) s_q <= 2'b11;
      else if (CE) s_q <= {D2, D1};
    end
  end

  assign Q = C ? (r_q[0] & s_q[0]) : (r_q[1] & s_q[1]);

endmodule
