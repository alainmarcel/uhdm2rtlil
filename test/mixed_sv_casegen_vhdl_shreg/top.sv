// A case generate on the depth picks the instantiation; the default arm
// would be a plain wire.
module mixed_sv_casegen_vhdl_shreg #(parameter int DEPTH = 3)
  (input logic clk, en, input logic [4:0] d, output logic [4:0] q);
  case (DEPTH)
    1: begin : g1
      shreg_core #(.W(5), .N(1)) u (.clk(clk), .en(en), .d(d), .q(q));
    end
    3: begin : g3
      shreg_core #(.N(DEPTH), .W($bits(d))) u (.clk(clk), .en(en), .d(d), .q(q));
    end
    default: begin : gd
      assign q = d;
    end
  endcase
endmodule
