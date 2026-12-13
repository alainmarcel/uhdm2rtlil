// SV -> VHDL -> SV: the VHDL generic map leaves W OPEN, so the default
// declared for it applies (5), while K is overridden (3).
module mixxref_generic_map_open (input  logic [7:0] a,
   output logic [7:0] y);
  vopen u_v (.a(a), .y(y));
endmodule
