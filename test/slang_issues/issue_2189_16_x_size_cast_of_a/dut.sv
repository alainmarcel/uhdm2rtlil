// MikePopoloski/slang#2189 (closed): `16'({>>{x}})`: size cast of a streaming concatenation to a wider type is rejected; request for compat-mode acceptance
// https://github.com/MikePopoloski/slang/issues/2189
// Code block(s) from the issue; harvested by test/slang_issues/harvest.py

// ---- b0.sv
module m (input [3:0] x, output [15:0] y);
  assign y = 16'({>>{x}});
endmodule

