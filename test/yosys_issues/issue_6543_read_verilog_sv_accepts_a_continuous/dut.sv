// YosysHQ/yosys#6543 (open): read_verilog -sv accepts a continuous assignment to a variable with a declaration initializer
// https://github.com/YosysHQ/yosys/issues/6543
// Code block(s) from the issue; harvested by test/yosys_issues/harvest.py

// ---- b0.sv
module top(output wire y);
    logic q = 1'b0;
    assign q = 1'b1;
    assign y = q;
endmodule

