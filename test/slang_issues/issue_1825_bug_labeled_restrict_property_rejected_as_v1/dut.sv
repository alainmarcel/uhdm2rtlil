// MikePopoloski/slang#1825 (closed): [bug] Labeled `restrict property` rejected as "expected a declaration name"
// https://github.com/MikePopoloski/slang/issues/1825
// Code block(s) from the issue (variant v1); harvested by test/slang_issues/harvest.py

// ---- b0.sv
module m(input logic clk, a);
  restrict property (@(posedge clk) a);      // accepted
  l1: assert   property (@(posedge clk) a);  // accepted
  l2: assume   property (@(posedge clk) a);  // accepted
  l3: cover    property (@(posedge clk) a);  // accepted
  l4: restrict property (@(posedge clk) a);  // rejected
endmodule

