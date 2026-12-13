// SV core: a W-bit adder with carry out; the module's own default is W = 4.
module add_sv #(parameter int W = 4)
               (input  logic [W-1:0] a, b,
                output logic [W-1:0] s,
                output logic         co);
  assign {co, s} = a + b;
endmodule
