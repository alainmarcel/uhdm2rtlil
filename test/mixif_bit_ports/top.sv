// SV 4-state `logic` binds to VHDL 2-state BIT / BIT_VECTOR ports.
module mixif_bit_ports (input  logic [7:0] a, b,
                        input  logic       inv,
                        output logic [7:0] y,
                        output logic       par);
  bit_core u (.a(a), .b(b), .inv(inv), .y(y), .par(par));
endmodule
