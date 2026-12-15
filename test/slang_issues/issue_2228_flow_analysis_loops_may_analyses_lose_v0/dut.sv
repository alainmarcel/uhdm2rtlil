// MikePopoloski/slang#2228 (open): Flow analysis loops: may-analyses lose loop-body state, static loop variables aren't unrolled, `continue` hides a latch
// https://github.com/MikePopoloski/slang/issues/2228
// Code block(s) from the issue (variant v0); harvested by test/slang_issues/harvest.py

// ---- b0.sv
module m(input logic [7:0] g, output logic [7:0] b);
  integer i;
  always_comb
    for (i = 0; i < 8; i = i + 1) b[i] = g[i];   // -Winferred-latch: latch inferred for 'b'
endmodule

