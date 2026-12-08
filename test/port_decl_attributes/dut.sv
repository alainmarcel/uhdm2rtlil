// A user attribute on a port declaration must reach the port wire, as it
// does for an internal signal (issue #1918).  An unannotated port gets
// nothing.
//
// Non-ANSI form (dut): Surelog puts the attribute on the port AND on the net
// it wraps, and the port's net never goes through import_net.
// ANSI form (ansi_child): Surelog dropped the attribute before writing the
// UHDM (fixed in Surelog #4389).
module ansi_child ((* mark_ain *) input logic [3:0] a,
                   input logic [3:0] b,
                   (* mark_aout = "x" *) output logic [3:0] y);
  assign y = a ^ b;
endmodule

module dut (a, b, y, y2);
  (* mark_in *) input [3:0] a;
  input [3:0] b;
  (* mark_out = "x" *) output [3:0] y;
  output [3:0] y2;
  (* mark_wire *) wire [3:0] t;
  assign t = a ^ b;
  assign y = t;
  ansi_child u_ansi (.a(a), .b(b), .y(y2));
endmodule
