// YosysHQ/yosys#6549 (reduced): f(i) over a module port inside a loop and on a constant argument
module top (input logic [3:0] a, output logic y, output logic z, output logic w);
    function automatic logic f(input int k); f = a[k]; endfunction
    always_comb begin y = 1'b1; for (int i = 0; i < 4; i++) y = y && f(i); end
    always_comb begin z = 1'b1; for (int i = 0; i < 4; i++) z = z && a[i]; end
    always_comb begin w = f(2); end
endmodule
