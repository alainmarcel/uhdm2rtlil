// MikePopoloski/slang#2116: an int localparam holding a 1-bit logical result keeps value 1
module top(input int a, b, c, d, output int p, q, output int pc, qc);
  localparam int A = 1, B = 0, C = 1, D = 0;
  localparam int P = A ? B : C -> D;
  localparam int Q = A ? B : C <-> D;
  assign pc = P;
  assign qc = Q;
  assign p = a ? b : c -> d;
  assign q = a ? b : c <-> d;
endmodule
