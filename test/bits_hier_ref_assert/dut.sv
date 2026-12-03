// povik/yosys-slang#424: $bits of a hierarchical reference
module sub (input logic [3:0] x, output logic [3:0] y);
  assign y = x;
endmodule
module top (input logic clk, input logic [3:0] d, output logic [7:0] w);
  sub u (.x(d), .y());
  assign w = $bits(u.x);
  always @(posedge clk) begin
    a_width: assert ($bits(u.x) == 4);
  end
endmodule
