// SV 8-bit vectors bind to VHDL `natural range 0 to 255` ports.  The tools
// map a VHDL integer subtype to an SV int; the 8-bit actuals zero-extend
// in and the result is truncated back to 8 bits.
module mixif_natural_range_port (input  logic [7:0] a, b,
                                 output logic [7:0] y);
  int yi;
  nat_mid u (.a(int'(a)), .b(int'(b)), .y(yi));
  assign y = yi[7:0];
endmodule
