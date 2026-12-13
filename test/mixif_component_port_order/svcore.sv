// SystemVerilog core: a small ALU (add, subtract, and, xor).
module alu_sv (input  logic [1:0] op,
               input  logic [7:0] a, b,
               output logic [7:0] y);
  always_comb
    case (op)
      2'b00: y = a + b;
      2'b01: y = a - b;
      2'b10: y = a & b;
      default: y = a ^ b;
    endcase
endmodule
