// povik/yosys-slang#421: a labelled assertion in a loop
module top (input logic clk, input logic [2:0] a, input logic [2:0] b);
  always @(posedge clk) begin
    for (int j = 0; j < 3; j++) begin
      a_pair: assert (!(a[j] && b[j]));
    end
  end
endmodule
