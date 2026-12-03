// YosysHQ/yosys#6500: a modport output the module never assigns
interface ifc;
  logic [3:0] x;
  logic       done;
  modport ctrl (output x, output done);
endinterface
module user (input logic clk, input logic d, ifc.ctrl p);
  always_ff @(posedge clk) p.done <= d;
endmodule
module top (input logic clk, input logic d, output logic [3:0] y, output logic q);
  ifc i ();
  user u (.clk(clk), .d(d), .p(i));
  assign i.x = 4'h5;
  assign y   = i.x;
  assign q   = i.done;
endmodule
