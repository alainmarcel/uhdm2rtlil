// An SV real parameter overrides a VHDL REAL generic.
module mixif_generic_real (input  logic [7:0]  a,
                           output logic [11:0] y);
  localparam real G = 2.75;
  gain_core #(.GAIN(G)) u (.a(a), .y(y));
endmodule
