// SV core: scale by GAIN * 4 rounded to an integer, GAIN a REAL parameter.
module gain_sv #(parameter real GAIN = 1.0)
                (input  logic [7:0]  a,
                 output logic [11:0] y);
  localparam int K = int'(GAIN * 4.0);
  assign y = a * 4'(K);
endmodule
