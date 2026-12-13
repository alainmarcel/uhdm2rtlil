// The same design in SV alone, with the referenced signal passed as a port.
module ref_top (input  logic [7:0] a,
                input  logic       m,
                output logic [7:0] y);
  assign y = m ? a + 8'd9 : a ^ 8'h96;
endmodule
