// The SV side: a lane (rotate a byte left by N, add) and, for the
// reference only, the same four lanes built by an SV generate loop.
module rotadd_sv #(parameter int N = 0)
                  (input  logic [7:0] a, b,
                   output logic [7:0] y);
  logic [15:0] d;
  assign d = {a, a} << N;
  assign y = d[15:8] + b;
endmodule

module lanes_ref (input  logic [31:0] a, b,
                  output logic [31:0] y);
  for (genvar i = 0; i < 4; i++) begin : g
    rotadd_sv #(.N(2 * i + 1)) u (.a(a[8*i +: 8]), .b(b[8*i +: 8]),
                              .y(y[8*i +: 8]));
  end
endmodule
