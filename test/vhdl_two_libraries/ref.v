// Hand-written reference: GHDL's own netlist names both entities `c`.
module vhdl_two_libraries(input a, input b, output y0, output y1);
  assign y0 = a ^ b;
  assign y1 = a & b;
endmodule
