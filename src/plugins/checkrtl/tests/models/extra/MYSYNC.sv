// checkrtl_model: a two-flop synchronizer cell of a library the plugin does not know
module MYSYNC (input logic CLK, D, output logic Q);
  logic meta;
  always_ff @(posedge CLK) begin
    meta <= D;
    Q    <= meta;
  end
endmodule
