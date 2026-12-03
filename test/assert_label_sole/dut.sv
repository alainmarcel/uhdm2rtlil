// povik/yosys-slang#422: a sole labelled assertion keeps its label
module top (input logic clk, input logic [7:0] a, input logic [7:0] b);
  always @(posedge clk) begin
    a_sole: assert (a != 8'h01);
  end
  always @(posedge clk) begin
    a_first: assert (b != 8'h03);
    a_second: assert (b != 8'h04);
  end
endmodule
