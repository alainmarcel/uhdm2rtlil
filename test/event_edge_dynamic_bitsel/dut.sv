// povik/yosys-slang#426: an edge on a variable-indexed bit is the async set of the flop
module top (input logic clk, input logic [3:0] v, input logic [1:0] k, output logic q);
  always @(posedge clk or posedge v[k]) begin
    if (v[k]) q <= 1'b1;
    else q <= 1'b0;
  end
endmodule
