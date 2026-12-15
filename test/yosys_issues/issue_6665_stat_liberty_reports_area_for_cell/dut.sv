// YosysHQ/yosys#6665 (open): `stat -liberty` reports `Area for cell type $scopeinfo is unknown!` for metadata `$scopeinfo` cells
// https://github.com/YosysHQ/yosys/issues/6665
// Code block(s) from the issue; harvested by test/yosys_issues/harvest.py

// ---- b0.sv
// repro.sv
module top(input logic clk, input logic a, output logic y);
    always_ff @(posedge clk) begin : blk
        y <= ~a;
    end
endmodule

