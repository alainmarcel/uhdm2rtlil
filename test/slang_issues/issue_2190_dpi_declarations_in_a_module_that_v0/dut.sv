// MikePopoloski/slang#2190 (closed): DPI declarations in a module that is not instantiated are compared with the design's
// https://github.com/MikePopoloski/slang/issues/2190
// Code block(s) from the issue (variant v0); harvested by test/slang_issues/harvest.py

// ---- b0.sv
module Used;
  export "DPI-C" function bump;
  function void bump(inout int v); v = v + 1; endfunction
endmodule
module Unused;
  export "DPI-C" function bump;
  function void bump(input int v); endfunction
endmodule
module Top;
  Used u ();
endmodule

