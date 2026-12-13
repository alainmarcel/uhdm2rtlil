// The SV side: a PARAMETERIZED interface whose width comes from the shim's
// parameter, which VHDL sets from a generic.
interface add_if #(parameter int W = 4);
  logic [W-1:0] a, b, s;
  logic         co;
endinterface

module add_ifc #(parameter int W = 4) (add_if bus);
  assign {bus.co, bus.s} = bus.a + bus.b;
endmodule

module add_flat #(parameter int W = 4)
                 (input  logic [W-1:0] a, b,
                  output logic [W-1:0] s,
                  output logic         co);
  add_if #(.W(W)) bus ();
  assign bus.a = a;
  assign bus.b = b;
  assign s     = bus.s;
  assign co    = bus.co;
  add_ifc #(.W(W)) u (.bus(bus));
endmodule
