// SV 1-bit logic binds to VHDL BOOLEAN ports (false = 0, true = 1).
module mixif_boolean_port (input  logic [7:0] a, b,
                           input  logic       signd,
                           output logic       lt, eq);
  cmp_core u (.a(a), .b(b), .signd(signd), .lt(lt), .eq(eq));
endmodule
