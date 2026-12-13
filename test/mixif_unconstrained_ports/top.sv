// SV binds the same VHDL entity, whose ports are UNCONSTRAINED, at two
// widths: each instance's port ranges come from its SV actuals.
module mixif_unconstrained_ports (input  logic [3:0]  a4, b4,
                                  input  logic [11:0] a12, b12,
                                  output logic [3:0]  s4,
                                  output logic [11:0] s12,
                                  output logic        co4, co12);
  uadd u4  (.a(a4),  .b(b4),  .s(s4),  .co(co4));
  uadd u12 (.a(a12), .b(b12), .s(s12), .co(co12));
endmodule
