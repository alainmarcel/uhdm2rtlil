// Three instances of the VHDL multiplier on the same operands (the second
// with the operands swapped, the third positionally); their products are
// XORed together, which is the product again only if all three are right.
module mixed_sv_xor3_vhdl_mul (input logic [3:0] a, b, output logic [7:0] p);
  logic [7:0] p1, p2, p3;
  mul_core #(.W(4)) u1 (.a(a), .b(b), .p(p1));
  mul_core #(.W(4)) u2 (.a(b), .b(a), .p(p2));
  mul_core #(4) u3 (a, b, p3);
  assign p = p1 ^ p2 ^ p3;
endmodule
