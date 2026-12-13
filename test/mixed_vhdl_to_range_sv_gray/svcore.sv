// SV core: binary -> Gray and Gray -> binary of an 8-bit word.
module gray_core (input  logic [7:0] bin,
                  input  logic [7:0] gin,
                  output logic [7:0] gray,
                  output logic [7:0] bout);
  assign gray = bin ^ (bin >> 1);
  always_comb begin
    bout[7] = gin[7];
    for (int i = 6; i >= 0; i--) bout[i] = bout[i+1] ^ gin[i];
  end
endmodule
