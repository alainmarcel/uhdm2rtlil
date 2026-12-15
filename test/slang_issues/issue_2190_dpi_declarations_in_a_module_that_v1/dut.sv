// MikePopoloski/slang#2190 (closed): DPI declarations in a module that is not instantiated are compared with the design's
// https://github.com/MikePopoloski/slang/issues/2190
// Code block(s) from the issue (variant v1); harvested by test/slang_issues/harvest.py

// ---- b0.sv
module Top;
  import "DPI-C" function void c_bump(inout int v);
  if (0) begin : g
    import "DPI-C" function void c_bump(input int v);
  end
endmodule

