// SV core: index of the highest set bit of an N-bit vector, $clog2 wide.
module hibit_core #(parameter int N = 8)
  (input  logic [N-1:0]         v,
   output logic [$clog2(N)-1:0] idx,
   output logic                 none);
  always_comb begin
    idx = '0;
    for (int i = 0; i < N; i++) if (v[i]) idx = $clog2(N)'(i);
  end
  assign none = (v == '0);
endmodule
