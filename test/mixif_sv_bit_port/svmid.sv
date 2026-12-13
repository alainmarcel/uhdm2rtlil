// An SV module with 2-state BIT ports.
module rot_bit (input  bit [7:0] a, b,
                input  bit [2:0] n,
                output bit [7:0] y);
  rot_sv u (.a(a), .b(b), .n(n), .y(y));
endmodule
