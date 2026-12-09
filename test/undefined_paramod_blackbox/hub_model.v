// Behavioural stand-in for the undefined `hub`: a black box to the readers
// (`read_verilog -lib`), a model to Verilator.
module hub #(parameter P = 0, parameter W = 1) (
  input  [31:0]  a_i,
  input  [W-1:0] b_i,
  output [31:0]  hrdata,
  output [W-1:0] r_o
);
  assign hrdata = a_i + P;
  assign r_o = ~b_i;
endmodule
