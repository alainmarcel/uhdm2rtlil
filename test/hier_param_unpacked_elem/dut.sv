// povik/yosys-slang#423: hierarchical read of an unpacked array parameter
module leaf #(parameter int P[2] = '{0, 3}) ();
endmodule
module top (output logic [31:0] w);
  leaf u ();
  assign w = u.P[1];
endmodule
