// A SystemVerilog enum drives a VHDL enumeration port.  The SV enum lists
// the same literals in the same order, so its encoding equals the VHDL
// position number, which the VHDL side reads back with op_t'pos.
typedef enum logic [1:0] {OP_ADD, OP_SUB, OP_AND, OP_XOR} op_e;

module mixif_enum_pos_attr (input  logic [1:0] op,
                              input  logic [7:0] a, b,
                              output logic [7:0] y);
  op_e o;
  assign o = op_e'(op);
  enum_mid u (.op(o), .a(a), .b(b), .y(y));
endmodule
