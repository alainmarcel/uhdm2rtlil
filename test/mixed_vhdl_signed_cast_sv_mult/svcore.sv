// SV core: signed 6x6 multiply with a sign flag.
module smul_core (input  logic signed [5:0]  a, b,
                  output logic signed [11:0] p,
                  output logic               neg);
  assign p   = a * b;
  assign neg = p[11];
endmodule
