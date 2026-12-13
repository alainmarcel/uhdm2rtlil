// SV core: per-nibble saturating increment of N packed nibbles, plus a
// per-nibble "was saturated" flag.
module nibinc_core #(parameter int N = 4)
  (input  logic [4*N-1:0] x,
   output logic [4*N-1:0] y,
   output logic [N-1:0]   sat);
  for (genvar i = 0; i < N; i++) begin : g
    assign sat[i] = &x[4*i +: 4];
    assign y[4*i +: 4] = sat[i] ? x[4*i +: 4] : x[4*i +: 4] + 4'd1;
  end
endmodule
