// MikePopoloski/slang#2188 (closed): `@(posedge null)` in a property clocking event is rejected as "not integral"; request for compat-mode acceptance
// https://github.com/MikePopoloski/slang/issues/2188
// Code block(s) from the issue; harvested by test/slang_issues/harvest.py

// ---- b0.sv
`define default_clk null

module m (input a, output y);
  property p;
    @(posedge `default_clk) a;
  endproperty
  assign y = a;
endmodule

