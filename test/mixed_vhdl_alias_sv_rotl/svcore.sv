// SV core: rotate left by a variable amount, and the count of leading zeros
// of the result.
module rotl_core (input  logic [7:0] x,
                  input  logic [2:0] n,
                  output logic [7:0] y,
                  output logic [3:0] lz);
  assign y = (x << n) | (x >> (4'd8 - {1'b0, n}));
  always_comb begin
    lz = 4'd8;
    for (int i = 0; i < 8; i++) if (y[i]) lz = 4'(7 - i);
  end
endmodule
