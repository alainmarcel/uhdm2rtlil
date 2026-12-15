// YosysHQ/yosys#6608 (closed): read_verilog -sv: ANSI unpacked array port is a syntax error
// https://github.com/YosysHQ/yosys/issues/6608
// Code block(s) from the issue; harvested by test/yosys_issues/harvest.py

// ---- b0.sv
module child(output logic [9:0] o [1:0]);
    assign o[0] = 10'h1;
    assign o[1] = 10'h2;
endmodule

module top(output logic [9:0] o [1:0]);
    child u(.o(o));
endmodule

// ---- b1.sv
module m(o);
    output [9:0] o [1:0];
endmodule

