// The same design in SV alone: the written signal becomes a port.
module ref_top (input  logic [7:0] a, b,
                output logic [7:0] y);
  assign y = a + (b ^ 8'h5a);
endmodule
