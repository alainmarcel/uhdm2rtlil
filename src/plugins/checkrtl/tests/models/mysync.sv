// A cell of a library the plugin has no model of.  As a black box the
// crossing into it is not seen at all; with the model found in a directory
// (no rebuild of the plugin) it is a synchronizer, and still no finding, and
// the same cell with a second reader of the unsynchronized signal is one.
module t (input logic clk_a, clk_b, d, output logic q, r);
  logic a_q;
  always_ff @(posedge clk_a) a_q <= d;
  MYSYNC u_sync (.CLK(clk_b), .D(a_q), .Q(q));
  always_ff @(posedge clk_b) r <= a_q;
endmodule
