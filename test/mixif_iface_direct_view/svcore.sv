// The SV side: an ALU whose ONLY port is an interface, and the standard
// workaround for instantiating it from VHDL -- a shim with flat ports that
// instantiates the interface and wires its members.
interface alu_if;
  logic [1:0] op;
  logic [7:0] a, b, y;
endinterface

module alu_ifc (alu_if m);
  always_comb
    case (m.op)
      2'd0: m.y = m.a + m.b;
      2'd1: m.y = m.a - m.b;
      2'd2: m.y = m.a & m.b;
      default: m.y = m.a ^ m.b;
    endcase
endmodule

module alu_flat (input  logic [1:0] op,
                 input  logic [7:0] a, b,
                 output logic [7:0] y);
  alu_if m ();
  assign m.op = op;
  assign m.a  = a;
  assign m.b  = b;
  assign y      = m.y;
  alu_ifc u (.m(m));
endmodule
