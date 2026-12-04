// SPDX-FileCopyrightText: 2026 Chili.CHIPS*ba
//
// SPDX-License-Identifier: BSD-3-Clause
//
// checkrtl_model: the output has the clocks of both inputs; its select may come from any clock
//
// BUFGMUX_CTRL in plain RTL for checkrtl: the
// clock multiplexer whose select may change at any time (UG472). With it instead
// of a black box, the checker sees that the output has the clocks of both inputs,
// and accepts a select from a flop of any clock.
//
// Each clock has an enable in a latch that is open while that clock is low, after
// a two-flop synchronizer of S. The primitive has no such flops: they stand for
// its guarantee, the difference from BUFGMUX, whose select from another clock
// stays a finding. The wait of one clock for the other is left out: it changes no
// crossing. So this is no simulation model, unlike BUFGMUX.sv.

module BUFGMUX_CTRL (
    input  logic I0,
    input  logic I1,
    input  logic S,
    output logic O
);

  logic s0_m, s0;  // the select, synchronized to each clock
  logic s1_m, s1;
  logic en0, en1;  // which clock is on

  always_ff @(posedge I0) begin
    s0_m <= S;
    s0   <= s0_m;
  end

  always_ff @(posedge I1) begin
    s1_m <= S;
    s1   <= s1_m;
  end

  always_latch if (!I0) en0 = ~s0;
  always_latch if (!I1) en1 = s1;

  assign O = (I0 & en0) | (I1 & en1);

endmodule
