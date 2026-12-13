// The opcode crosses the wrapper as an enum (cast in, cast back out), and
// a package typedef names the data type.
package alu_types;
  typedef enum logic [1:0] {ADD = 2'd0, OR = 2'd1, SHL = 2'd2, NAND = 2'd3} op_e;
  typedef logic [7:0] word_t;
endpackage

module mixed_sv_enum_cast_vhdl_alu import alu_types::*;
  (input word_t a, b, input logic [1:0] op, output word_t y);
  op_e e;
  always_comb e = op_e'(op);
  alu2_core u (.a(a), .b(b), .op(logic'(e[1]) ? {1'b1, e[0]} : {1'b0, e[0]}), .y(y));
endmodule
