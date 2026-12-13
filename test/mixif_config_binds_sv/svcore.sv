// The SV side: the ALU, and a decoy with the same ports that the VHDL
// configuration must NOT pick.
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

module decoy_sv (input  logic [1:0] op,
                 input  logic [7:0] a, b,
                 output logic [7:0] y);
  assign y = a | b;
endmodule
