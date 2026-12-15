// YosysHQ/yosys#6597 (open): read_verilog -sv: a write to an out-of-range index of an inner packed dimension modifies the neighbouring element
// https://github.com/YosysHQ/yosys/issues/6597
// Code block(s) from the issue; harvested by test/yosys_issues/harvest.py

// ---- b0.sv
module top (output logic [7:0] w);
  logic [1:0][3:0] a;
  always_comb begin
    a = 8'h00;
    a[0][5] = 1'b1;          // index 5 is outside [3:0]: the write has no effect
  end
  assign w = a;
endmodule

