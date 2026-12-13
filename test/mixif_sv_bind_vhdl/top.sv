// An SV `bind` inserts a checker module into every instance of a VHDL
// ENTITY (Questa-only in the vendor tools).  The checker's assertion holds,
// so the design still equals the VHDL core, and the bound $check must be
// in the netlist (test_structural.ys counts it).
module and_chk (input logic [1:0] op, input logic [7:0] a, b, y);
  always_comb
    if (op == 2'b10) assert (y == (a & b));
endmodule

bind alu_core and_chk chk (.op(op), .a(a), .b(b), .y(y));

module mixif_sv_bind_vhdl (input  logic [1:0] op,
                           input  logic [7:0] a, b,
                           output logic [7:0] y);
  alu_core u (.op(op), .a(a), .b(b), .y(y));
endmodule
