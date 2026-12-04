// Flip-flops on both edges of one clock.
module one_edge (input logic clk, input logic d, output logic q);
  // fine: a module that only uses the falling edge
  always_ff @(negedge clk) q <= d;
endmodule

module clkedge (input logic clk, clk2, input logic [3:0] d, output logic [3:0] q, output logic q2, q3);
  always_ff @(posedge clk) q[2:0] <= d[2:0];
  // the odd one: half a cycle from and to the others
  always_ff @(negedge clk) q[3] <= q[0] ^ d[3];
  // another clock on its falling edge only: fine
  always_ff @(negedge clk2) q2 <= d[0];
  one_edge u (.clk, .d(d[1]), .q(q3));
endmodule
