// YosysHQ/yosys#6514 (closed): Add prep -formal flag
// https://github.com/YosysHQ/yosys/issues/6514
// Code block(s) from the issue (variant v0); harvested by test/yosys_issues/harvest.py

// ---- b0.sv
module top(output a, b);
    wire x_bits = 'x;
    assign a = x_bits;
    assign b = x_bits;
endmodule

