// The SV side: a module with a REAL input port, folded to an integer gain.
module scale_sv (input  logic [7:0]  a,
                 input  real         gain,
                 output logic [9:0] y);
  assign y = a * 2'($rtoi(gain));
endmodule
