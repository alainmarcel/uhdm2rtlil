// YosysHQ/yosys#6514 (closed): Add prep -formal flag
// https://github.com/YosysHQ/yosys/issues/6514
// Code block(s) from the issue (variant v1); harvested by test/yosys_issues/harvest.py

// ---- b0.sv
module top(output a, b);
    assign a = 'x;
    assign b = 'x;
endmodule

