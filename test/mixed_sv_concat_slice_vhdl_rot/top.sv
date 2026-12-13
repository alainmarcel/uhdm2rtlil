// The word is split into four nibbles, re-concatenated in the port map,
// and the result comes back through indexed part-selects (+: and -:).
module mixed_sv_concat_slice_vhdl_rot (input logic [15:0] x, input logic [3:0] amt,
                                       output logic [15:0] y);
  logic [3:0] n0, n1, n2, n3;
  logic [15:0] r;
  assign {n3, n2, n1, n0} = x;
  rot_core u (.x({n3, n2, n1[3:2], n1[1:0], n0}), .amt({amt[3], amt[2:1], amt[0]}), .y(r));
  for (genvar i = 0; i < 4; i++) begin : g
    assign y[i*4 +: 4] = r[i*4+3 -: 4];
  end
endmodule
