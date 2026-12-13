// The SV side: a requester and a responder that talk through MODPORTS of
// one interface, wrapped in a flat-port shim for VHDL.
interface rr_if;
  logic [1:0] op;
  logic [7:0] a, b, y;
  modport req (output op, a, b, input y);
  modport rsp (input op, a, b, output y);
endinterface

module requester (rr_if.req m, input logic [1:0] op, input logic [7:0] a, b,
                  output logic [7:0] y);
  assign m.op = op;
  assign m.a  = a;
  assign m.b  = b;
  assign y    = m.y;
endmodule

module responder (rr_if.rsp s);
  always_comb
    case (s.op)
      2'd0: s.y = s.a + s.b;
      2'd1: s.y = s.a - s.b;
      2'd2: s.y = s.a & s.b;
      default: s.y = s.a ^ s.b;
    endcase
endmodule

module rr_flat (input  logic [1:0] op,
                input  logic [7:0] a, b,
                output logic [7:0] y);
  rr_if bus ();
  requester u_req (.m(bus.req), .op(op), .a(a), .b(b), .y(y));
  responder u_rsp (.s(bus.rsp));
endmodule
