// An SV `bind` onto a VHDL entity whose checker reads the entity's
// INTERNAL signal t (not a port), one SV level below the top.  bind onto
// VHDL is Questa-only.  The assertion holds, so the design equals the VHDL
// leaf, and the bound $check must be in the netlist.
module t_chk (input logic [7:0] a, t);
  always_comb assert (t == (a ^ 8'h3c));
endmodule

bind vleaf t_chk chk (.a(a), .t(t));

module smid (input  logic [7:0] a,
             output logic [7:0] y);
  vleaf u_l (.a(a), .y(y));
endmodule

module mixxref_bind_vhdl_internal (input  logic [7:0] a,
                                   output logic [7:0] y);
  smid u_m (.a(a), .y(y));
endmodule
