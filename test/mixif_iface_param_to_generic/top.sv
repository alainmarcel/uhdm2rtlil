// A PARAMETERIZED SV interface reaches a VHDL entity: the module behind the
// interface port sizes the VHDL generic from the interface ($bits of a
// member) and wires the members to the VHDL ports through a modport, the
// VHDL outputs writing interface members.
interface add_if #(parameter int W = 4);
  logic [W-1:0] a, b, s;
  logic         co;
  modport host (output a, b, input s, co);
  modport dev  (input a, b, output s, co);
endinterface

module add_dev (add_if.dev d);
  add_core #(.W($bits(d.a))) u (.a(d.a), .b(d.b), .s(d.s), .co(d.co));
endmodule

module mixif_iface_param_to_generic (input  logic [6:0] a, b,
                                     output logic [6:0] s,
                                     output logic       co);
  add_if #(.W(7)) bus ();
  assign bus.a = a;
  assign bus.b = b;
  assign s     = bus.s;
  assign co    = bus.co;
  add_dev u (.d(bus.dev));
endmodule
