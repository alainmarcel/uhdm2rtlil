// SV core: add or subtract, chosen by a BIT parameter; a second bit
// parameter swaps the operands.
module as_sv #(parameter bit SUB = 1'b0, parameter bit SWAP = 1'b0)
              (input  logic [7:0] a, b,
               output logic [7:0] y);
  logic [7:0] l, r;
  assign l = SWAP ? b : a;
  assign r = SWAP ? a : b;
  assign y = SUB ? l - r : l + r;
endmodule
