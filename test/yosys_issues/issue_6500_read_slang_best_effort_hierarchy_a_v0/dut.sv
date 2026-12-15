// YosysHQ/yosys#6500 (open): read_slang --best-effort-hierarchy: a modport output the module never assigns becomes a driven output port ("connected to constants")
// https://github.com/YosysHQ/yosys/issues/6500
// Code block(s) from the issue (variant v0); harvested by test/yosys_issues/harvest.py

// ---- b0.sv
interface ifc;
  logic [3:0] x;
  logic       done;
  modport ctrl (output x, output done);  // x: listed as output, never assigned
endinterface

module user (input logic clk, input logic d, ifc.ctrl p);
  always_ff @(posedge clk) p.done <= d;  // p.x is never assigned
endmodule

module top (input logic clk, input logic d, output logic [3:0] y, output logic q);
  ifc i ();
  user u (.clk(clk), .d(d), .p(i));
  assign i.x = 4'h5;                     // the only driver of x
  assign y   = i.x;
  assign q   = i.done;
endmodule

