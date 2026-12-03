// MikePopoloski/slang#2147 (related): default argument values of a function call
module top(input logic [7:0] i, output int y1, y2, y3, y4);
  localparam int a = 1;
  localparam int x = 10;
  function automatic int g(int p, int q = 3);
    return p + q;
  endfunction
  assign y1 = g(4);        // 7
  assign y2 = g(4, 5);     // 9
  assign y3 = g(i);        // i+3
  // A constant call folds in Surelog (chipsalliance/Surelog#4357).
  localparam int G = g(1); // 4
  assign y4 = G;
endmodule
