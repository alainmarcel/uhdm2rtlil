// Level 1 (SV) overrides level 2's generic N = 6.  Four levels, SV -> VHDL
// -> SV -> VHDL: K = 2 * (N + 1) = 14.  Every default gives a different K
// (level 2's N = 2: 6; level 3's M = 5: 10; level 4's own: 9), so a lost
// override cannot pass.
module mixxref_default_two_levels_up (input  logic [7:0] a,
   output logic [7:0] y);
  vmid #(.N(6)) u_a (.a(a), .y(y));
endmodule
