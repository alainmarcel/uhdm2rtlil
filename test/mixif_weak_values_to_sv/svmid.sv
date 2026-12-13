// The SV side undoes a mask of 8'b10101010 that the VHDL side applied with
// the WEAK std_logic values 'H' and 'L'; only H -> 1 and L -> 0 (the
// mixed-language tools' 9-state -> 4-state mapping) makes it cancel.
module unmask (input  logic [1:0] op,
               input  logic [7:0] am, b,
               output logic [7:0] y);
  alu_sv u (.op(op), .a(am ^ 8'b10101010), .b(b), .y(y));
endmodule
