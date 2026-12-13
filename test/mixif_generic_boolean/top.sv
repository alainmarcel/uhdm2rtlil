// SV parameters drive VHDL BOOLEAN generics: a bit parameter (1'b1) and a
// comparison result (1'b0 here).  Questa / Xcelium map a Verilog 0 / 1 to
// false / true.
module mixif_generic_boolean (input  logic       clk,
                              input  logic [7:0] a, b,
                              output logic [7:0] y);
  localparam bit DO_SUB = 1'b1;
  localparam int STAGES = 1;
  as_core #(.SUB(DO_SUB), .REG(STAGES > 0)) u (.clk(clk), .a(a), .b(b), .y(y));
endmodule
