// SV WRITES an internal signal of a VHDL instance (assign u_v.k = ...).
// NOT standard: Questa allows reading VHDL signals from SV but forbids
// assigning them (SignalSpy is the workaround); tested as the natural reading.
module mixxref_sv_hier_write_vhdl (input  logic [7:0] a, b,
                                   output logic [7:0] y);
  vk u_v (.a(a), .y(y));
  assign u_v.k = b ^ 8'h5a;
endmodule
