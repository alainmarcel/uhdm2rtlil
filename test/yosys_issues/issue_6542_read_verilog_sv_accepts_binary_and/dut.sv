// YosysHQ/yosys#6542 (open): `read_verilog -sv` accepts binary `~&` and `~|` without a diagnostic
// https://github.com/YosysHQ/yosys/issues/6542
// Code block(s) from the issue; harvested by test/yosys_issues/harvest.py

// ---- b0.sv
module top(input wire a, b, output wire nand_y, nor_y);
    assign nand_y = a ~& b;
    assign nor_y  = a ~| b;
endmodule

