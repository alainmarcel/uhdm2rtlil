// read_sv drops a macro DEFINED inside a `synthesis translate_off` region
// (fx68k's SIMULBUGX32).  The shape lives in fp_macro.sv, read only by
// test_structural.ys with read_sv: the workflow reads dut.sv through the
// Surelog binary and read_verilog, whose translate_off handling differs.
module filterprotected_macro_def(input logic [7:0] a, output logic [7:0] y);
  assign y = a;
endmodule
