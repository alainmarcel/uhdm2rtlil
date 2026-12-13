// SV core: unpacks a packed instruction word internally (struct) and
// computes a result from its fields.
module fields_core (input  logic [15:0] insn,
                    input  logic [7:0]  rs,
                    output logic [7:0]  rd,
                    output logic        wr);
  typedef struct packed {
    logic [3:0] op;
    logic [3:0] dst;
    logic [7:0] imm;
  } insn_t;
  insn_t i;
  assign i  = insn;
  assign wr = (i.dst != 4'h0);
  always_comb
    case (i.op[1:0])
      2'd0: rd = rs + i.imm;
      2'd1: rd = rs & i.imm;
      2'd2: rd = rs | i.imm;
      default: rd = {i.dst, i.op} ^ rs;
    endcase
endmodule
