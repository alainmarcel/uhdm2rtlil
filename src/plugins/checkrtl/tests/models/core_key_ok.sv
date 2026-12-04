// SPDX-FileCopyrightText: 2026 Chili.CHIPS*ba
//
// SPDX-License-Identifier: BSD-3-Clause
//
// the crypto core with all its inputs of its own clock: no finding
// without: none
// with:    none

module t (
    input  logic         clk_a,
    input  logic         clk_b,
    input  logic [255:0] key,
    input  logic         ready,
    output logic [127:0] tdata
);
  logic [255:0] key_q;
  logic         ready_q;
  always_ff @(posedge clk_b) key_q <= key;
  always_ff @(posedge clk_b) ready_q <= ready;
  chacha20poly1305_encrypt_decrypt_shared u_aead (
      .clk_80p0              (clk_b),
      .encrypt_key           (key_q),
      .encrypt_m_axis_tready (ready_q),
      .encrypt_m_axis_tdata  (tdata)
  );
endmodule
