// YosysHQ/yosys#6596 (closed): read_verilog evaluates case item expressions at their own width instead of the width of the case statement
// https://github.com/YosysHQ/yosys/issues/6596
// Code block(s) from the issue; harvested by test/yosys_issues/harvest.py

// ---- b0.sv
module top (input [3:0] s, output reg [1:0] o, output eq4);
  always @* begin
    case (s)
      2'b11 + 2'b01: o = 2'd1;   // 4 at the 4-bit case width, 0 at 2 bits
      2'b10 + 2'b11: o = 2'd2;   // 5 at the 4-bit case width, 1 at 2 bits
      default:       o = 2'd0;
    endcase
  end
  assign eq4 = (s == 2'b11 + 2'b01);   // the same comparison written with ==
endmodule

