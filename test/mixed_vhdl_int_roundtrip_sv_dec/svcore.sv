// SV core: 3-to-8 one-hot decoder with enable, and its reverse encoder.
module dec_core (input  logic [2:0] sel,
                 input  logic       en,
                 output logic [7:0] onehot,
                 output logic [2:0] back);
  assign onehot = en ? (8'b1 << sel) : 8'b0;
  always_comb begin
    back = 3'd0;
    for (int i = 0; i < 8; i++) if (onehot[i]) back = 3'(i);
  end
endmodule
