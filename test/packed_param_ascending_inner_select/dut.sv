// MikePopoloski/slang#2131: element select of a signed multi-dim packed parameter with an ascending inner range
module top(output logic o1, output logic [1:0] o2, output logic o3);
  localparam bit signed [1:-1][0:3] P = 12'hc3a;
  localparam bit [0:3] ROW = P[1];
  assign o1 = P[1][0];
  assign o2 = P[1][0 +: 2];
  assign o3 = ROW[0];
endmodule
