// (* ASYNC_REG *) marks the first flop of a synchronizer.  A marked flop with
// no second stage (its output goes into logic) is still a finding
// (YosysHQ/yosys#6565).
module one (input logic clk_a, clk_b, d, output logic y);
  logic a_q;
  (* ASYNC_REG = "TRUE" *) logic m1;
  always_ff @(posedge clk_a) a_q <= d;
  always_ff @(posedge clk_b) begin m1 <= a_q; y <= ~m1; end
endmodule
