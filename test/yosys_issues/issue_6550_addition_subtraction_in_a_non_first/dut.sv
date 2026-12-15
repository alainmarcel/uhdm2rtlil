// YosysHQ/yosys#6550 (open): Addition/subtraction in a non-first index of a multi-dimensional unpacked array is read with a different width (silent misread, read and write)
// https://github.com/YosysHQ/yosys/issues/6550
// Code block(s) from the issue; harvested by test/yosys_issues/harvest.py

// ---- b0.sv
module base2d(input clk, input [2:0] a, input [15:0] d, input we, input [0:0] r, input [2:0] q, output ok);
    reg [15:0] m [0:1][0:7];
    wire [2:0] an = a + 1'b1;
    wire [2:0] am = a - 1'b1;
    wire [2:0] ao = a | 3'd1;
    wire [0:0] rn = r + 1'b1;
    always @(posedge clk) if (we) m[r][a] <= d;
    assign ok = (m[0][a + 1'b1] == m[0][an]);
endmodule

// ---- b1.sv
module wr2(input clk, input [2:0] a, input [15:0] d, input we, input [0:0] r, input [2:0] q, output reg ok);
    reg [15:0] ma [0:1][0:7];
    reg [15:0] mb [0:1][0:7];
    wire [2:0] an = a + 1'b1;
    always @(posedge clk) if (we) begin ma[0][a + 1'b1] <= d; mb[0][an] <= d; end
    always @* ok = (ma[0][q] === mb[0][q]);
endmodule

