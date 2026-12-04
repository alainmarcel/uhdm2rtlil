// SPDX-FileCopyrightText: 2026 Chili.CHIPS*ba
//
// SPDX-License-Identifier: BSD-3-Clause
//
// checkrtl_model: the output has the clocks of both inputs; a select from another clock is a finding
//
// BUFGMUX in plain RTL for checkrtl: a
// glitch-free clock multiplexer. With it instead of a black box, the checker
// sees that the output has the clocks of both inputs, and that both clocks
// sample the select.
//
// Each clock has an enable in a latch that is open while that clock is low, and
// goes on only after the other one is off. S is sampled with no synchronizer,
// so a select from another clock is a finding. It must hold for a few clocks of
// both inputs. The primitive switches on its clock enables, whose missed setup can
// glitch the output (UG953, BUFGCTRL): the model never does, so only the finding on
// S says it. CLK_SEL_TYPE is not modeled ("SYNC", the default).

module BUFGMUX #(
    parameter CLK_SEL_TYPE = "SYNC"
) (
    input  logic I0,
    input  logic I1,
    input  logic S,
    output logic O
);

  logic s0 = 1'b0, s1 = 1'b0;  // the select, as each clock samples it
  logic on0_m = 1'b1, on0 = 1'b1;  // clock 0 is on, as clock 1 sees it
  logic on1_m = 1'b0, on1 = 1'b0;  // clock 1 is on, as clock 0 sees it
  logic en0, en1;  // which clock is on
  logic run0 = 1'b1, run1 = 1'b0;  // en0, en1 from a flop, for the other clock

  always_ff @(posedge I0) begin
    s0    <= S;
    run0  <= ~s0 & ~on1;
    on1_m <= run1;
    on1   <= on1_m;
  end

  always_ff @(posedge I1) begin
    s1    <= S;
    run1  <= s1 & ~on0;
    on0_m <= run0;
    on0   <= on0_m;
  end

  always_latch if (!I0) en0 = ~s0 & ~on1;
  always_latch if (!I1) en1 = s1 & ~on0;

  assign O = (I0 & en0) | (I1 & en1);

endmodule
