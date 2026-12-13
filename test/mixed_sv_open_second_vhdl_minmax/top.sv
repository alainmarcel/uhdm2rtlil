// Two instances: the first, by position, gives mn; the second, by name with
// its operands swapped, gives mx and leaves its mn output open.
module mixed_sv_open_second_vhdl_minmax (input logic [6:0] a, b,
                                         output logic [6:0] mn, mx);
  logic [6:0] unused_mx;
  minmax_core u1 (a, b, mn, unused_mx);
  minmax_core u2 (.mn(), .mx(mx), .b(a), .a(b));
endmodule
