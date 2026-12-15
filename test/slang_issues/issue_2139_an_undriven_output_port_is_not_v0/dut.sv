// MikePopoloski/slang#2139 (closed): An undriven output port is not reported when its only driver is in an unselected generate branch
// https://github.com/MikePopoloski/slang/issues/2139
// Code block(s) from the issue (variant v0); harvested by test/slang_issues/harvest.py

// ---- b0.sv
module child #(parameter int MODE = 0) (input logic a, output logic y);
  if (MODE == 0) begin : g0
    assign y = a;
  end else begin : g1
    // nothing drives y
  end
endmodule

module plain (input logic a, output logic y);
  // y is never driven, and no generate is involved
endmodule

module always_missing (input logic a, output logic y);
  if (0) begin : g
    assign y = a;
  end
endmodule

module top (input logic a, output logic y0, output logic y1, output logic y2);
  child #(.MODE(1)) u_gen   (.a(a), .y(y0));
  plain             u_plain (.a(a), .y(y1));
  always_missing    u_zero  (.a(a), .y(y2));
endmodule

