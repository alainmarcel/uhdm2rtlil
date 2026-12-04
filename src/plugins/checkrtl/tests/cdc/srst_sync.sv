// A two-flop synchronizer with a synchronous reset and no enable (YosysHQ/yosys#6565).
// Once synthesis has made $sdff cells of it, the reset pin is not a load
// enable: the first flop captures at every edge.
module srst (input logic clk_a, clk_b, rst_b, d, output logic y);
  logic a_q, m1;
  always_ff @(posedge clk_a) a_q <= d;
  always_ff @(posedge clk_b)
    if (rst_b) {y, m1} <= '0; else {y, m1} <= {m1, a_q};
endmodule
module srst_en (input logic clk_a, clk_b, rst_b, en, d, output logic y);
  logic a_q, m1;
  always_ff @(posedge clk_a) a_q <= d;
  always_ff @(posedge clk_b)
    if (rst_b) m1 <= '0; else if (en) m1 <= a_q;
  always_ff @(posedge clk_b)
    if (rst_b) y <= '0; else y <= m1;
endmodule
