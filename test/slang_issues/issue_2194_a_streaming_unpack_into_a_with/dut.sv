// MikePopoloski/slang#2194 (closed): A streaming unpack into a with range is analyzed as a write of the whole array
// https://github.com/MikePopoloski/slang/issues/2194
// Code block(s) from the issue; harvested by test/slang_issues/harvest.py

// ---- b0.sv
module Top(input logic [15:0] x, input logic [7:0] y,
  output logic [31:0] __o_a, output logic [7:0] __o_a_0, output logic [7:0] __o_a_1, output logic [7:0] __o_a_2, output logic [7:0] __o_a_3);
  logic [7:0] a [4];
  always_comb {>>{a with [2:3]}} = x;
  always_comb a[0] = y;
  always_comb a[1] = y;

  // controllable/observable ports added by test/yosys_issues/observe.py
  assign __o_a = a;
  assign __o_a_0 = a[0];
  assign __o_a_1 = a[1];
  assign __o_a_2 = a[2];
  assign __o_a_3 = a[3];
endmodule

