// The width goes down three levels: the top's 7 becomes 2 in the middle's
// default, the middle overrides it back from its own parameter, and the
// leaf wrapper passes it on to the VHDL generic by name.
module leaf_w #(parameter int LW = 1)
  (input logic clk, rst, en, up, ld, input logic [LW-1:0] d, output logic [LW-1:0] q);
  cnt_core #(.W(LW)) u (.clk(clk), .rst(rst), .en(en), .up(up), .ld(ld), .d(d), .q(q));
endmodule

module mid_w #(parameter int MW = 2, parameter int DUMMY = 5)
  (input logic clk, rst, en, up, ld, input logic [MW-1:0] d, output logic [MW-1:0] q);
  leaf_w #(.LW(MW + DUMMY - 5)) u (.*);
endmodule

module mixed_sv_param3lvl_vhdl_counter #(parameter int W = 7)
  (input logic clk, rst, en, up, ld, input logic [W-1:0] d, output logic [W-1:0] q);
  mid_w #(.MW(W)) u (.clk, .rst, .en, .up, .ld, .d, .q);
endmodule
