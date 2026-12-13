// The SV leaf: two parameters, W used for a value, K for another.
module lf2_sv #(parameter int W = 5, parameter int K = 1)
               (input  logic [7:0] a,
                output logic [7:0] y);
  assign y = (a ^ 8'(W * 17)) + 8'(K);
endmodule
