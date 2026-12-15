// YosysHQ/yosys#6549 (open): Size cast of a signed loop variable, passed as a function argument and used as an index, is read as out-of-range (silent misread)
// https://github.com/YosysHQ/yosys/issues/6549
// Code block(s) from the issue; harvested by test/yosys_issues/harvest.py

// ---- b0.sv
module base_ref #(parameter int N = 16) (input logic [N-1:0] a, input logic clk, output logic y);
    localparam int FB = $clog2(N);
    function automatic logic f(input int k); f = a[k]; endfunction
    always_comb begin y = 1'b1; for (int i = 0; i < N; i++) y = y && f(i); end
endmodule
module base_cast #(parameter int N = 16) (input logic [N-1:0] a, input logic clk, output logic y);
    localparam int FB = $clog2(N);
    function automatic logic f(input logic [FB-1:0] k); f = a[k]; endfunction
    always_comb begin y = 1'b1; for (int i = 0; i < N; i++) y = y && f(FB'(i)); end
endmodule

