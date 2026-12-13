// An SV module and ports in MIXED CASE.
module AluMid (input  logic [1:0] OpCode,
               input  logic [7:0] DataA, DataB,
               output logic [7:0] Result);
  alu_sv u (.op(OpCode), .a(DataA), .b(DataB), .y(Result));
endmodule
