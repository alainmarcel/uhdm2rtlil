// The SystemVerilog core: a small ALU.
module alu_core #(parameter int W = 4)
  (input  logic [W-1:0] a, b,
   input  logic [1:0]   op,
   output logic [W-1:0] y,
   output logic         z);
  always_comb begin
    case (op)
      2'd0: y = a + b;
      2'd1: y = a - b;
      2'd2: y = a & b;
      default: y = a ^ b;
    endcase
    z = (y == '0);
  end
endmodule
