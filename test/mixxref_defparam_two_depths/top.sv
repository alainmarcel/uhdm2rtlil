// The same SV module at two depths; a defparam reaches only the deep one,
// below the VHDL level (u_v.u_s.W = 11), the shallow one keeps W = 4.
// Non-standard: no tool documents a defparam THROUGH a VHDL level (Questa
// forbids defparam across the boundary); tested as the natural reading.
module mixxref_defparam_two_depths (input  logic [7:0] a, b,
                                    output logic [7:0] y, z);
  lf_sv u_s (.a(a), .y(y));
  vmid u_v (.a(b), .y(z));
  defparam u_v.u_s.W = 11;
endmodule
