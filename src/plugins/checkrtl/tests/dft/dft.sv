// Clocks and asynchronous resets a tester does not control, and the same
// with a bypass that the test mode pin `tm` (scan enable `se`) switches in.
module div_clk (input logic clk, rst_n, d, output logic q);       // divided clock
  logic div;
  always_ff @(posedge clk or negedge rst_n) if (!rst_n) div <= 1'b0; else div <= ~div;
  always_ff @(posedge div) q <= d;
endmodule
module div_clk_tm (input logic clk, rst_n, tm, d, output logic q); // ... bypassed in test mode
  logic div;
  always_ff @(posedge clk or negedge rst_n) if (!rst_n) div <= 1'b0; else div <= ~div;
  wire c = tm ? clk : div;
  always_ff @(posedge c) q <= d;
endmodule
module icg (input logic clk, en, se, output logic gclk);           // latch-based clock gate
  logic en_l;
  always_latch if (!clk) en_l = en | se;
  assign gclk = clk & en_l;
endmodule
module gate_clk (input logic clk, en, d, output logic q);          // gate with no test enable
  logic en_l;
  always_latch if (!clk) en_l = en;
  wire g = clk & en_l;
  always_ff @(posedge g) q <= d;
endmodule
module gate_clk_tm (input logic clk, en, tm, d, output logic q);   // gate opened in test mode
  logic g;
  icg u_icg (.clk, .en, .se(tm), .gclk(g));
  always_ff @(posedge g) q <= d;
endmodule
module off_clk (input logic clk, tm, d, output logic q);           // clock off in test mode
  wire g = clk & ~tm;
  always_ff @(posedge g) q <= d;
endmodule
module sync_rst (input logic clk, rst_n, d, output logic q);       // reset from a synchronizer
  logic [1:0] s;
  always_ff @(posedge clk or negedge rst_n) if (!rst_n) s <= '0; else s <= {s[0], 1'b1};
  always_ff @(posedge clk or negedge s[1]) if (!s[1]) q <= 1'b0; else q <= d;
endmodule
module sync_rst_tm (input logic clk, rst_n, tm, d, output logic q); // ... bypassed in test mode
  logic [1:0] s;
  always_ff @(posedge clk or negedge rst_n) if (!rst_n) s <= '0; else s <= {s[0], 1'b1};
  wire r_n = tm ? rst_n : s[1];
  always_ff @(posedge clk or negedge r_n) if (!r_n) q <= 1'b0; else q <= d;
endmodule
module soft_rst (input logic clk, rst_n, clr, d, output logic q);  // reset gated by an input
  wire r_n = rst_n & ~clr;
  always_ff @(posedge clk or negedge r_n) if (!r_n) q <= 1'b0; else q <= d;
endmodule
module pol_clk_tm (input logic clk, pol, tm, d, output logic q);  // polarity chosen by a register,
  logic pol_q;                                                     // inverter bypassed in test mode:
  always_ff @(posedge clk) pol_q <= pol;                           // both inputs of the select are clk
  wire clk_n = tm ? clk : ~clk;
  wire c = pol_q ? clk_n : clk;
  always_ff @(posedge c) q <= d;
endmodule
module dft (input logic clk, rst_n, en, clr, tm, d, output logic [9:0] q);
  logic g;
  div_clk     u0 (.clk, .rst_n, .d, .q(q[0]));
  div_clk_tm  u1 (.clk, .rst_n, .tm, .d, .q(q[1]));
  gate_clk    u2 (.clk, .en, .d, .q(q[2]));
  gate_clk_tm u3 (.clk, .en, .tm, .d, .q(q[3]));
  off_clk     u4 (.clk, .tm, .d, .q(q[4]));
  sync_rst    u5 (.clk, .rst_n, .d, .q(q[5]));
  sync_rst_tm u6 (.clk, .rst_n, .tm, .d, .q(q[6]));
  soft_rst    u7 (.clk, .rst_n, .clr, .d, .q(q[7]));
  pol_clk_tm  u8 (.clk, .pol(en), .tm, .d, .q(q[9]));
  always_ff @(posedge clk or negedge rst_n) if (!rst_n) q[8] <= 1'b0; else q[8] <= d;  // fine
endmodule
