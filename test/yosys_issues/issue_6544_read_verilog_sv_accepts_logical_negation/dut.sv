// YosysHQ/yosys#6544 (open): `read_verilog -sv` accepts logical negation followed by another unary operator without parentheses
// https://github.com/YosysHQ/yosys/issues/6544
// Code block(s) from the issue; harvested by test/yosys_issues/harvest.py

// ---- b0.sv
module top(input wire [1:0] v, output wire [7:0] y);
    assign y[0] = !|v;
    assign y[1] = !~v;
    assign y[2] = !&v;
    assign y[3] = !^v;
    assign y[4] = !~^v;
    assign y[5] = !^~v;
    assign y[6] = !~&v;
    assign y[7] = !~|v;
endmodule

