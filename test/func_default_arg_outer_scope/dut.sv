// MikePopoloski/slang#2147: a default argument is evaluated in the scope that
// CONTAINS the subroutine (IEEE 1800-2023 13.5.3), so f's `y = a + x` reads
// the MODULE x (10), not the earlier formal x (20): Y is 11.  Folded by
// Surelog (chipsalliance/Surelog#4357).
module top(output int y);
  localparam int a = 1;
  localparam int x = 10;
  function automatic int f(int x = 20, int y = a + x);
    return y;
  endfunction
  localparam int Y = f();
  assign y = Y;
endmodule
