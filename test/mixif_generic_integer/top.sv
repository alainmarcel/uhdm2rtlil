// An SV int parameter (an expression over a localparam) overrides a VHDL
// integer (positive) generic that sizes the entity's ports.
module mixif_generic_integer (input  logic [5:0] a, b,
                              output logic [5:0] s,
                              output logic       co);
  localparam int HALF = 3;
  add_core #(.W(2 * HALF)) u (.a(a), .b(b), .s(s), .co(co));
endmodule
