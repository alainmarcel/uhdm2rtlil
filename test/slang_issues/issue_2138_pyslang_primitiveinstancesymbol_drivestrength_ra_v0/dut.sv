// MikePopoloski/slang#2138 (closed): [pyslang] PrimitiveInstanceSymbol.driveStrength raises TypeError when the gate has a drive strength
// https://github.com/MikePopoloski/slang/issues/2138
// Code block(s) from the issue (variant v0); harvested by test/slang_issues/harvest.py

// ---- b0.sv
module top (input logic a, input logic b, output logic y, output logic z);
  and (strong1, strong0) g_strong (y, a, b);
  and                    g_plain  (z, a, b);
endmodule

