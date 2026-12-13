// The inputs are copied bit by bit in an always_comb for loop, and the
// one-hot output goes through a unique case that maps each value to itself.
module mixed_sv_always_comb_vhdl_dec (input logic en, input logic [2:0] sel,
                                      input logic [7:0] req,
                                      output logic [7:0] oh, output logic [3:0] hi);
  logic [7:0] rq, o;
  logic [2:0] s;
  always_comb begin
    for (int i = 0; i < 8; i++) rq[i] = req[i];
    s = '0;
    for (int i = 2; i >= 0; i--) s[i] = sel[i];
  end
  dec_core u (.en(en), .sel(s), .req(rq), .oh(o), .hi(hi));
  always_comb begin
    case (o)
      8'h01, 8'h02, 8'h04, 8'h08: oh = o;
      8'h10, 8'h20, 8'h40, 8'h80: oh = o;
      default: oh = 8'h00;
    endcase
  end
endmodule
