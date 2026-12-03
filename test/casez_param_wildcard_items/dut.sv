// YosysHQ/yosys#6525: casez wildcard bits from a parameter in a later item expression
module top (input [9:0] x, output reg y);
  localparam [6:0] DC = 7'b???????;
  always @* begin
    y = 1'b0;
    casez (x)
      {7'b0000000, 3'b001},
      {DC, 3'b010}: y = 1'b1;
    endcase
  end
endmodule
