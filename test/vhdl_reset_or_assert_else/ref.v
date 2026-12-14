// What the VHDL computes (GHDL's synthesis rejects the assertion in the
// else of an edge, so this reference is hand-written).  c1's reset
// `rst or z` is checked against GHDL's synthesis in the PR description.
module vhdl_reset_or_assert_else(input clk, rst, z, en, input [3:0] d,
                                 output reg [3:0] q1, output reg [3:0] q2);
  wire a = rst | z;
  always @(posedge clk or posedge a)
    if (a) q1 <= 4'h3;
    else if (en) q1 <= q1 + d;
  always @(posedge clk or posedge rst)
    if (rst) q2 <= 4'h0;
    else if (en) q2 <= q2 ^ d;
endmodule
