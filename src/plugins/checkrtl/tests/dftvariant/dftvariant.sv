// A clock gate whose test enable is the test pin in two instances and tied
// to 0 in the third.  Constants are kept per module, so the instances are
// given copies of the module, one per state, for the analysis: the gates
// of u0 and u1 are open in test mode, the gate of u2 is not.
module icg (input logic clk_i, en_i, test_en_i, output logic clk_o);
  logic en_l;
  always_latch if (!clk_i) en_l = en_i | test_en_i;
  assign clk_o = clk_i & en_l;
endmodule
module blk (input logic clk, en, tm, d, output logic q);
  logic g;
  icg u_icg (.clk_i(clk), .en_i(en), .test_en_i(tm), .clk_o(g));
  always_ff @(posedge g) q <= d;
endmodule
module dftvariant (input logic clk, tm, d, input logic [2:0] en, output logic [2:0] q);
  blk u0 (.clk, .en(en[0]), .tm(tm),   .d, .q(q[0]));
  blk u1 (.clk, .en(en[1]), .tm(tm),   .d, .q(q[1]));
  blk u2 (.clk, .en(en[2]), .tm(1'b0), .d, .q(q[2]));   // test enable tied off
endmodule
