// YosysHQ/yosys#6609 (closed): read_verilog -sv: parameter port `integer name = expr` is a syntax error
// https://github.com/YosysHQ/yosys/issues/6609
// Code block(s) from the issue; harvested by test/yosys_issues/harvest.py

// ---- b0.sv
module m #(
    parameter N = 6,
    integer WIDTH = $clog2(N)
) (
    output [WIDTH-1:0] y
);
    assign y = '0;
endmodule

