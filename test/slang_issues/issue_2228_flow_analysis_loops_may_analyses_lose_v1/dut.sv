// MikePopoloski/slang#2228 (open): Flow analysis loops: may-analyses lose loop-body state, static loop variables aren't unrolled, `continue` hides a latch
// https://github.com/MikePopoloski/slang/issues/2228
// Code block(s) from the issue (variant v1); harvested by test/slang_issues/harvest.py

// ---- b0.sv
module m(input logic [3:0] c, output logic [3:0] x);
  always_comb
    for (int i = 0; i < 4; i++) begin
      if (c[i]) continue;
      x[i] = 1'b1;
    end
endmodule

