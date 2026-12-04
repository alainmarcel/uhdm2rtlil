// Reset styles mixed in one module, on different signals.
module one_style (input logic clk, rst_n, input logic [1:0] d, output logic [1:0] q);
  // fine: every flop has the same asynchronous, active-low reset
  always_ff @(posedge clk or negedge rst_n)
    if (!rst_n) q <= '0;
    else        q <= d;
endmodule

module rststyle (input logic clk, arst_n, arst, srst, input logic [5:0] d, output logic [5:0] q,
                 output logic [1:0] q2);
  // asynchronous, active low: the majority
  always_ff @(posedge clk or negedge arst_n)
    if (!arst_n) q[2:0] <= '0;
    else         q[2:0] <= d[2:0];
  // asynchronous, active high: another polarity
  always_ff @(posedge clk or posedge arst)
    if (arst) q[3] <= 1'b0;
    else      q[3] <= d[3];
  // synchronous: another style
  always_ff @(posedge clk)
    if (srst) q[4] <= 1'b0;
    else      q[4] <= d[4];
  // no reset: not a style
  always_ff @(posedge clk) q[5] <= d[5];
  one_style u (.clk, .rst_n(arst_n), .d(d[1:0]), .q(q2));
endmodule
