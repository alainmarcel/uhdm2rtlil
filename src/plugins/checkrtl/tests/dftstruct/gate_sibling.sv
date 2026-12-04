// The latch of a clock gate, when the gate and the registers it clocks are in
// sibling modules and the module that connects them has no register of its
// own: the latch still only makes a clock, and is not reported.
module gs_gate (input logic clk_i, en_i, scan_i, output logic clk_o);
  logic clk_en;
  always_latch if (clk_i == 1'b0) clk_en <= en_i | scan_i;
  assign clk_o = clk_i & clk_en;
endmodule
module gs_sleep (input logic clk_i, en_i, scan_i, output logic clk_gated_o);
  gs_gate u_gate (.clk_i, .en_i, .scan_i, .clk_o(clk_gated_o));
endmodule
module gs_regs (input logic clk, d, output logic q);
  always_ff @(posedge clk) q <= d;
endmodule
module gate_sibling (input logic clk_i, en_i, scan_i, d, input logic [1:0] din, output logic q, output logic [1:0] hold);
  logic clk;
  gs_sleep u_sleep (.clk_i, .en_i, .scan_i, .clk_gated_o(clk));
  gs_regs  u_regs  (.clk, .d, .q);
  always_latch if (en_i) hold = din;      // a latch that holds data: reported
endmodule
