// A synchronizer whose first flop has a load enable (Golson, SNUG 2014, 5.6).
module cdc_sync_enable (input logic clk_a, clk_b, d, en, output logic y1, y2);
  logic a_q, m1, m2;
  always_ff @(posedge clk_a) a_q <= d;
  // the first flop holds unless `en`: its metastable value feeds its own input
  always_ff @(posedge clk_b) if (en) m1 <= a_q;
  always_ff @(posedge clk_b) y1 <= m1;
  // fine: synchronize every cycle, and enable after
  always_ff @(posedge clk_b) m2 <= a_q;
  always_ff @(posedge clk_b) if (en) y2 <= m2;
endmodule
