// An unreset register that decides what others capture (Sutherland, DVCon 2013).
module xctrl (input logic clk, rst_n, d, a, b, output logic y, z, w);
  logic sel, sel_r, dat;
  always_ff @(posedge clk) sel <= d;                 // no reset, decides y
  always_ff @(posedge clk or negedge rst_n) if (!rst_n) sel_r <= 1'b0; else sel_r <= d;
  always_ff @(posedge clk) dat <= a;                 // no reset, but only data
  always_ff @(posedge clk or negedge rst_n) if (!rst_n) y <= 1'b0; else if (sel) y <= a; else y <= b;
  always_ff @(posedge clk or negedge rst_n) if (!rst_n) z <= 1'b0; else if (sel_r) z <= dat;
  // no reset, but it captures a constant at every edge: known after the first
  logic tie;
  always_ff @(posedge clk) tie <= 1'b0;
  always_ff @(posedge clk or negedge rst_n) if (!rst_n) w <= 1'b0; else if (tie) w <= a; else w <= b;
endmodule
