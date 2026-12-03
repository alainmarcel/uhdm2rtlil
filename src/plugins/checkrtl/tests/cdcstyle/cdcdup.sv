// One signal, two synchronizers into the same clock (Golson, SNUG 2014, figure 9).
module cdcdup (input logic clk_a, clk_b, d, output logic y1, y2, y3, y4);
  logic a_q, m1, m2, m3, m4;
  always_ff @(posedge clk_a) a_q <= d;
  always_ff @(posedge clk_b) {y1, m1} <= {m1, a_q};
  always_ff @(posedge clk_b) {y2, m2} <= {m2, a_q};   // DUP
  // fine: a second signal, and the same signal into another clock
  logic a_r;
  always_ff @(posedge clk_a) a_r <= ~d;
  always_ff @(posedge clk_b) {y3, m3} <= {m3, a_r};
  always_ff @(posedge clk_a) {y4, m4} <= {m4, y1};
endmodule
// Sutherland: an unreset register that selects
