// YosysHQ/yosys#6610 (closed): Constant evaluation of a packed struct copy keeps only the low member
// https://github.com/YosysHQ/yosys/issues/6610
// Code block(s) from the issue; harvested by test/yosys_issues/harvest.py

// ---- b0.sv
package p;
    typedef struct packed { logic [3:0] a; logic [3:0] b; } t;
    function automatic t make();
        t v;
        v.a = 4'h1;
        v.b = 4'h2;
        make = v;
    endfunction
endpackage

module top (output logic [7:0] y);
    assign y = p::make();
endmodule

