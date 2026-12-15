// YosysHQ/yosys#6611 (closed): Imported package function aborts constant evaluation
// https://github.com/YosysHQ/yosys/issues/6611
// Code block(s) from the issue; harvested by test/yosys_issues/harvest.py

// ---- b0.sv
package p;
    function automatic logic [7:0] make();
        logic [7:0] v;
        v = 8'h12;
        make = v;
    endfunction
endpackage

import p::*;

module top (output logic [7:0] y);
    assign y = make();
endmodule

