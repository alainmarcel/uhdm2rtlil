// YosysHQ/yosys#6615 (closed): Variable inner index of a multi-dimensional unpacked array latches the other rows
// https://github.com/YosysHQ/yosys/issues/6615
// Code block(s) from the issue; harvested by test/yosys_issues/harvest.py

// ---- b0.sv
module top (
    input clk,
    input [1:0] sel,
    input [7:0] d,
    output logic [7:0] y
);
    logic [7:0] m [0:1][0:3];
    logic [7:0] f [0:1][0:3];
    for (genvar i = 0; i < 2; i++) begin : g
        always @(*) begin
            for (integer j = 0; j < 4; j = j + 1)
                m[i][j] = f[i][j];
            m[i][sel] = d;
        end
        always @(posedge clk) begin
            for (integer j = 0; j < 4; j = j + 1)
                f[i][j] <= m[i][j];
        end
    end
    assign y = f[0][0];
endmodule

