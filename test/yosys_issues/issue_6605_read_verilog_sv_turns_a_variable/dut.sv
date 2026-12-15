// YosysHQ/yosys#6605 (open): read_verilog -sv turns a variable declaration assignment with a non-constant initializer into a continuous assignment, without a warning
// https://github.com/YosysHQ/yosys/issues/6605
// Code block(s) from the issue; harvested by test/yosys_issues/harvest.py

// ---- b0.sv
module varinit(input logic [7:0] a, output logic [7:0] y);
    logic [7:0] snap = a;  // variable declaration assignment: initializes snap once, at time 0
    assign y = snap;
endmodule

// ---- b1.sv
module varinit_formal(input logic clk, input logic [7:0] a, output logic [7:0] y);
    logic [7:0] snap = a;  // variable declaration assignment: initializes snap once, at time 0
    assign y = snap;
    // False by IEEE 1800-2017 10.5: snap keeps its time-0 value, and a is a free input.
    always @(posedge clk) assert (y == a);
endmodule

// ---- b2.sv
module varinit_tb (__o_y);
    logic [7:0] a = 8'd0;
    logic [7:0] y;
    varinit dut(.a(a), .y(y));
    initial begin
        #1 a = 8'd7;
        #1 $display("a=%0d y=%0d", a, y);
        $finish;
    end

  // controllable/observable ports added by test/yosys_issues/observe.py
  output logic [7:0] __o_y;
  assign __o_y = y;
endmodule

