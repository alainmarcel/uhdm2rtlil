// A flop with an asynchronous set and an asynchronous reset (Mills, SNUG 2012, section 5).
module setreset (input logic clk, rstn, setn, rst2n, d, output logic q, q2, q3);
  always_ff @(posedge clk or negedge rstn or negedge setn)
    if (!rstn) q <= 1'b0; else if (!setn) q <= 1'b1; else q <= d;      // set and reset
  always_ff @(posedge clk or negedge rstn or negedge rst2n)
    if (!rstn) q2 <= 1'b0; else if (!rst2n) q2 <= 1'b0; else q2 <= d;   // two resets: fine
  always_ff @(posedge clk or negedge rstn)
    if (!rstn) q3 <= 1'b1; else q3 <= d;                                // one: fine
endmodule
