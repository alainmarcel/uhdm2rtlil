// A reset domain does not go through a clock synchronizer (YosysHQ/yosys#6565):
// what settles in m1, m2 settles whatever made a_q change, its reset included.
// rdc_same has no clock crossing: p is a_q one cycle later, and y captures a
// signal of another reset domain.
module rdc (input logic clk_a, clk_b, rst_a_n, rst_b_n, d, output logic y);
  logic a_q, m1, m2, p;
  always_ff @(posedge clk_a or negedge rst_a_n)
    if (!rst_a_n) a_q <= 0; else a_q <= d;
  always_ff @(posedge clk_b) begin m1 <= a_q; m2 <= m1; p <= m2; end
  always_ff @(posedge clk_b or negedge rst_b_n)
    if (!rst_b_n) y <= 0; else y <= p;
endmodule
module rdc_same (input logic clk, rst_a_n, rst_b_n, d, output logic y);
  logic a_q, p;
  always_ff @(posedge clk or negedge rst_a_n)
    if (!rst_a_n) a_q <= 0; else a_q <= d;
  always_ff @(posedge clk) p <= a_q;
  always_ff @(posedge clk or negedge rst_b_n)
    if (!rst_b_n) y <= 0; else y <= p;
endmodule
