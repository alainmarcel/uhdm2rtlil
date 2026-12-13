// An SV module with `logic signed` ports; it sign-extends c itself, so the
// signedness of its port declaration matters.
module smac_mid (input  logic signed [7:0]  a, b, c,
                 output logic signed [15:0] p,
                 output logic               lt);
  logic signed [15:0] c16;
  assign c16 = c;                // sign-extends: c is declared signed
  assign p   = a * b + c16;
  assign lt  = a < b;
endmodule
