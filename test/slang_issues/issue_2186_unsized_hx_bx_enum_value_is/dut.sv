// MikePopoloski/slang#2186 (closed): Unsized 'hx / 'bx enum value is rejected as "out of range" for a 4-state base type
// https://github.com/MikePopoloski/slang/issues/2186
// Code block(s) from the issue; harvested by test/slang_issues/harvest.py

// ---- b0.sv
module m (input [1:0] a, output logic [1:0] y);
  typedef enum logic [1:0] { S0 = 2'b00, S1 = 2'b01, SX = 'hx } st_t;
  st_t s;
  always_comb begin s = S0; y = a; end
endmodule

