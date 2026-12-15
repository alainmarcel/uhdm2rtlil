// povik/sv-elab#426 (open): Variable-indexed bit ends read_slang with “wire for symbol ... is missing”
// https://github.com/povik/sv-elab/issues/426
// Code block(s) from the issue; harvested by test/sv_elab_issues/harvest.py

// ---- b0.sv
module top (
  input  logic       clk,
  input  logic [3:0] v,
  input  logic [1:0] k,
  output logic       q
);
  always @(posedge clk or posedge v[k]) begin
    if (v[k]) q <= 1'b1;
    else q <= 1'b0;
  end
endmodule

