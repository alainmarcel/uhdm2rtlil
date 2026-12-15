// YosysHQ/yosys#6573 (open): abc9 drops alias names of a net (regression since 0.69)
// https://github.com/YosysHQ/yosys/issues/6573
// Code block(s) from the issue; harvested by test/yosys_issues/harvest.py

// ---- b0.sv
(* blackbox *)
module GT (input logic I, output logic O);
endmodule
(* blackbox *)
module CK (input logic I, output logic O);
endmodule

module xcvr (input logic refclk, output logic txoutclk);
  logic gt_txoutclk;
  GT u_gt (.I(refclk), .O(gt_txoutclk));
  assign txoutclk = gt_txoutclk;
endmodule

module wrapper (input logic refclk, output logic txoutclk);
  logic gt_txoutclk;
  xcvr u_xcvr (.refclk(refclk), .txoutclk(gt_txoutclk));
  assign txoutclk = gt_txoutclk;
endmodule

module phy (input logic refclk, output logic pipe_txoutclk_out);
  wrapper u_wrapper (.refclk(refclk), .txoutclk(pipe_txoutclk_out));
endmodule

module clkgen (input logic txoutclk, output logic user_clk);
  CK u_bufg (.I(txoutclk), .O(user_clk));
endmodule

module top (input logic refclk, input logic d, output logic q);
  logic pipe_txoutclk, user_clk;
  phy    u_phy    (.refclk(refclk), .pipe_txoutclk_out(pipe_txoutclk));
  clkgen u_clkgen (.txoutclk(pipe_txoutclk), .user_clk(user_clk));
  always_ff @(posedge user_clk) q <= d;
endmodule

