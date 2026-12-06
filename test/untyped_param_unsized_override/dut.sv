// An untyped parameter with a SIZED default (`parameter DWIDTH = 1'b1`) takes
// the type and range of the value finally assigned to it (IEEE 1800-2017
// 6.20.2): `#(.DWIDTH(5))` elaborates DWIDTH = 5, not the 1-bit truncation
// Surelog used to hand over (aib-phy aib_bus_sync, #1857).
module sync #(
  parameter DWIDTH = 1'b1,
  parameter [DWIDTH-1:0] RESET_VAL = {DWIDTH{1'h0}}
) (
  input  clk, rst_n,
  input  [DWIDTH-1:0] d,
  output reg [DWIDTH-1:0] q
);
  always @(posedge clk or negedge rst_n)
    if (!rst_n) q[DWIDTH-1:0] <= RESET_VAL;
    else        q[DWIDTH-1:0] <= d[DWIDTH-1:0];
endmodule

module dut (input clk, rst_n, input [4:0] d, output [4:0] q);
  sync #(.DWIDTH(5)) u (.clk(clk), .rst_n(rst_n), .d(d), .q(q));
endmodule
