// The SV side: an ALU whose ONLY port is an interface, and the standard
// workaround for instantiating it from VHDL -- a shim with flat ports that
// instantiates the interface and wires its members.
interface alu_if;
  logic [1:0] op;
  logic [7:0] a, b, y;
endinterface

module alu_ifc (alu_if bus);
  always_comb
    case (bus.op)
      2'd0: bus.y = bus.a + bus.b;
      2'd1: bus.y = bus.a - bus.b;
      2'd2: bus.y = bus.a & bus.b;
      default: bus.y = bus.a ^ bus.b;
    endcase
endmodule

module alu_flat (input  logic [1:0] op,
                 input  logic [7:0] a, b,
                 output logic [7:0] y);
  alu_if bus ();
  assign bus.op = op;
  assign bus.a  = a;
  assign bus.b  = b;
  assign y      = bus.y;
  alu_ifc u (.bus(bus));
endmodule
