// YosysHQ/yosys#6628 (open): read_verilog -sv evaluates the override of a typed parameter at the override expression's own width
// https://github.com/YosysHQ/yosys/issues/6628
// Code block(s) from the issue; harvested by test/yosys_issues/harvest.py

// ---- b0.sv
module child #(parameter logic [15:0] P = 0) (output logic [15:0] o);
  assign o = P;
endmodule
module top (output logic [15:0] o, output logic [15:0] o_local);
  localparam logic [7:0] U = 8'd200;
  child #(.P(U + 8'd100)) c (.o(o));       // override of a parameter with an explicit type
  localparam logic [15:0] L = U + 8'd100;  // the same expression in a typed localparam
  assign o_local = L;
endmodule

