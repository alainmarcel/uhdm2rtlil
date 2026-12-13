// SV core: byte-wise saturating add of two 16-bit words.
module bsat_core (input  logic [15:0] a, b,
                  output logic [15:0] s,
                  output logic [1:0]  ov);
  for (genvar i = 0; i < 2; i++) begin : g
    logic [8:0] t;
    assign t        = a[8*i +: 8] + b[8*i +: 8];
    assign ov[i]    = t[8];
    assign s[8*i +: 8] = t[8] ? 8'hff : t[7:0];
  end
endmodule
