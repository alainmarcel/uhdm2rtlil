// YosysHQ/yosys#6566 (open): memory_libmap: warn when it adds fabric logic to emulate read-first or transparency
// https://github.com/YosysHQ/yosys/issues/6566
// Code block(s) from the issue; harvested by test/yosys_issues/harvest.py

// ---- b0.sv
module t_rdfirst (input logic clk, we, re, input logic [4:0] wa, ra1, ra2,
                  input logic [31:0] d, output logic [31:0] q1, q2);
  logic [31:0] m [32];
  always_ff @(posedge clk) begin
    if (we) m[wa] <= d;
    if (re) begin q1 <= m[ra1]; q2 <= m[ra2]; end
  end
endmodule

