// SPDX-FileCopyrightText: 2026 Chili.CHIPS*ba
//
// SPDX-License-Identifier: BSD-3-Clause
//
// checkrtl_model: EOS comes from the configuration clock: used without a synchronizer it is a finding
//
// STARTUPE2 in plain RTL for checkrtl. With it
// instead of a black box, the checker sees that EOS comes from a flop of the
// configuration clock, which is asynchronous to every clock of the design.
//
// Only EOS is modeled. The other inputs are not sampled here (USRCCLKO is the
// CCLK pin), the other outputs are 0.

(* blackbox *)
module STARTUPE2_config (
    output logic clk,
    output logic done
);
endmodule

module STARTUPE2 #(
    parameter PROG_USR = "FALSE",
    parameter SIM_CCLK_FREQ = "0.0"
) (
    output logic CFGCLK,
    output logic CFGMCLK,
    output logic EOS,
    output logic PREQ,
    input  logic CLK,
    input  logic GSR,
    input  logic GTS,
    input  logic KEYCLEARB,
    input  logic PACK,
    input  logic USRCCLKO,
    input  logic USRCCLKTS,
    input  logic USRDONEO,
    input  logic USRDONETS
);

  logic cfg_clk, done;

  STARTUPE2_config u_config (
      .clk  (cfg_clk),
      .done (done)
  );

  always_ff @(posedge cfg_clk) EOS <= done;

  assign CFGCLK  = 1'b0;
  assign CFGMCLK = 1'b0;
  assign PREQ    = 1'b0;

endmodule
