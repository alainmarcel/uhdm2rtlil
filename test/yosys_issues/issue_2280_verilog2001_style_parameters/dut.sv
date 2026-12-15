// YosysHQ/yosys#2280 (closed): Verilog2001 style parameters
// https://github.com/YosysHQ/yosys/issues/2280
// Code block(s) from the issue; harvested by test/yosys_issues/harvest.py

// ---- b0.sv
module foo #(parameter int W) (input [W-1:0] x,
			       output logic [W-1:0] y);
   always_comb
     y = ~x;

endmodule // foo

