// YosysHQ/yosys#6629 (open): read_verilog/hierarchy: an expression connected to a wider input port is evaluated at its own width and zero-extended
// https://github.com/YosysHQ/yosys/issues/6629
// Code block(s) from the issue; harvested by test/yosys_issues/harvest.py

// ---- b0.sv
module pass (input [3:0] x, output [3:0] y);
  assign y = x;
endmodule
module top (input [1:0] p, input [1:0] q, output [3:0] y_sum, output [3:0] y_not, output [3:0] r);
  pass u1 (.x(p + q), .y(y_sum));   // 4-bit port: the sum keeps its carry
  pass u2 (.x(~p),    .y(y_not));   // 4-bit port: ~ applies to 4 bits
  assign r = p + q;                 // the same sum in a 4-bit continuous assignment
endmodule

