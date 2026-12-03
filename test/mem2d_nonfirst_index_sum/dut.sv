// YosysHQ/yosys#6550: a non-first index of a 2-D unpacked array is self-determined
module top(input clk, input [2:0] a, input [15:0] d, input we, input [0:0] r, input [2:0] q, output ok, output reg ok2);
    reg [15:0] m [0:1][0:7];
    wire [2:0] an = a + 1'b1;
    always @(posedge clk) if (we) m[r][a] <= d;
    assign ok = (m[0][a + 1'b1] == m[0][an]);
    reg [15:0] ma [0:1][0:7];
    reg [15:0] mb [0:1][0:7];
    always @(posedge clk) if (we) begin ma[0][a + 1'b1] <= d; mb[0][an] <= d; end
    always @* ok2 = (ma[0][q] === mb[0][q]);
endmodule
