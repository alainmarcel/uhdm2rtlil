// YosysHQ/yosys#6549: a function reading a module signal by its formal is not a compile-time constant
// (parity instead of the issue's AND, so random co-sim vectors exercise it)
module base_ref #(parameter int N = 16) (input logic [N-1:0] a, output logic y);
    function automatic logic f(input int k); f = a[k]; endfunction
    always_comb begin y = 1'b0; for (int i = 0; i < N; i++) y = y ^ f(i); end
endmodule
module base_cast #(parameter int N = 16) (input logic [N-1:0] a, output logic y);
    localparam int FB = $clog2(N);
    function automatic logic f(input logic [FB-1:0] k); f = a[k]; endfunction
    always_comb begin y = 1'b0; for (int i = 0; i < N; i++) y = y ^ f(FB'(i)); end
endmodule
module top(input logic [15:0] a, output logic y1, y2);
  base_ref r(.a(a), .y(y1));
  base_cast c(.a(a), .y(y2));
endmodule
