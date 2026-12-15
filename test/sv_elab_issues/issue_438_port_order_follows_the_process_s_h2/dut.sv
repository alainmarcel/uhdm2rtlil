// povik/sv-elab#438 (open): Port order follows the process's name interning order, not the declaration
// https://github.com/povik/sv-elab/issues/438
// Code block(s) from the issue (variant h2); harvested by test/sv_elab_issues/harvest.py

// ---- b0.sv
module simple (
  input I2,
  input I1,
  input I3
);
endmodule

