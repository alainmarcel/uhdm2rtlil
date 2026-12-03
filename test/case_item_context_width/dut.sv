// YosysHQ/yosys#6596: case items are evaluated at the width of the case (LRM 12.5)
module top (input [3:0] s, output reg [1:0] o, output eq4);
  always @* begin
    case (s)
      2'b11 + 2'b01: o = 2'd1;
      2'b10 + 2'b11: o = 2'd2;
      default:       o = 2'd0;
    endcase
  end
  assign eq4 = (s == 2'b11 + 2'b01);
endmodule
