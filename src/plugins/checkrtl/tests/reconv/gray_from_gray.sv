// A Gray counter that keeps only its Gray value and counts through its own
// Gray-to-binary conversion: the next value is `(x >> 1) ^ x` with `x`
// written twice, which is two adders until an optimisation merges them.
module gray_from_gray (
  input  logic clk_a, clk_b, inc,
  output logic hit
);
  logic [3:0] gray_a, gbin;
  assign gbin = gray_a ^ {1'b0, gbin[3:1]};            // Gray to binary
  always_ff @(posedge clk_a)
    if (inc) gray_a <= ((gbin + 4'd1) >> 1) ^ (gbin + 4'd1);

  logic [3:0] m, s;
  always_ff @(posedge clk_b) begin m <= gray_a; s <= m; end
  always_ff @(posedge clk_b) hit <= (s == 4'h8);
endmodule
