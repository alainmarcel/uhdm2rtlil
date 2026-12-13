// SV `int` ports bind to VHDL INTEGER ports (both 32-bit signed).
module mixif_integer_port (input  int   a, b,
                           output int   y,
                           output logic neg);
  int_core u (.a(a), .b(b), .y(y), .neg(neg));
endmodule
