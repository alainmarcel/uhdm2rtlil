// The typed VHDL ports are connected to 2-state bit vectors, an int-typed
// intermediate and a logic cast.
module mixed_sv_typed_ports_vhdl_absdiff (input logic [6:0] a, b, input logic inv,
                                          output logic [6:0] d, output logic lt);
  bit [6:0] ab;
  int bi;
  logic [6:0] dd;
  assign ab = a;
  assign bi = int'(b);
  absdiff_core u (.a(ab), .b(bi[6:0]), .inv(logic'(inv)), .d(dd), .lt(lt));
  assign d = 7'(dd);
endmodule
