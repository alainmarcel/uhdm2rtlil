// An SV module whose opcode port is an ENUM; it decodes it into the core's
// two-bit opcode.
typedef enum logic [1:0] {OP_ADD, OP_SUB, OP_AND, OP_XOR} op_e;

module enum_mid (input  op_e        op,
                 input  logic [7:0] a, b,
                 output logic [7:0] y);
  logic [1:0] opv;
  always_comb
    case (op)
      OP_ADD: opv = 2'd0;
      OP_SUB: opv = 2'd1;
      OP_AND: opv = 2'd2;
      default: opv = 2'd3;
    endcase
  alu_sv u (.op(opv), .a(a), .b(b), .y(y));
endmodule
