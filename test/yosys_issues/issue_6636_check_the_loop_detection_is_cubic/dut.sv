// YosysHQ/yosys#6636 (closed): `check`: the loop detection is cubic in the width of a `$mul` (116 s on one 4096-bit multiply since the cell has an edge model)
// https://github.com/YosysHQ/yosys/issues/6636
// Code block(s) from the issue; harvested by test/yosys_issues/harvest.py

// ---- b0.sv
module wide_mul (input logic clk, input logic [3:0] a, input logic [4095:0] d, output logic [255:0] y);
  logic [4095:0] m;
  always_ff @(posedge clk) m <= d;
  assign y = 256'(m >> (4096'(a) * 4096'(256)));
endmodule

