// YosysHQ/yosys#6596 (same root): constant arithmetic is context-determined, also as an == operand
module top(input [3:0] s, output [7:0] y1, output [7:0] y2, output [7:0] y3, output eq, output [7:0] y4);
  assign y1 = 4'hF + 4'h1;          // 8'h10
  assign y2 = 4'h0 - 4'h1;          // 8'hFF
  assign y3 = 4'h8 << 1;            // 8'h10
  assign eq = (s == 2'b11 + 2'b01); // s==4
  localparam [3:0] A = 4'hF;
  assign y4 = A + 1'b1;             // 8'h10
endmodule
