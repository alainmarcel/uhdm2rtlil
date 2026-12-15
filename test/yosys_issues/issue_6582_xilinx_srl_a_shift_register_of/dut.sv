// YosysHQ/yosys#6582 (open): xilinx_srl: a shift register of words, or one read through $bmux, stays in flip-flops
// https://github.com/YosysHQ/yosys/issues/6582
// Code block(s) from the issue; harvested by test/yosys_issues/harvest.py

// ---- b0.sv
module srl_bit #(parameter int W = 8, parameter int A = 5) (
  input  logic clk, we, input logic [A-1:0] addr,
  input  logic [W-1:0] din, output logic [W-1:0] dout);
  for (genvar b = 0; b < W; b++) begin : g
    logic [2**A-1:0] sr;
    always_ff @(posedge clk) if (we) sr <= {sr[2**A-2:0], din[b]};
    assign dout[b] = sr[addr];      // sr[addr+:1] maps with read_slang too
  end
endmodule

// ---- b1.sv
module srl_word #(parameter int W = 8, parameter int A = 5) (
  input  logic clk, we, input logic [A-1:0] addr,
  input  logic [W-1:0] din, output logic [W-1:0] dout);
  logic [2**A-1:0][W-1:0] sr;
  always_ff @(posedge clk) if (we) sr <= {sr[2**A-2:0], din};
  assign dout = sr[addr];
endmodule

