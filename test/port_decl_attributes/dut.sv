// A user attribute on a port declaration must reach the port wire, as it
// does for an internal signal (issue #1918).  Non-ANSI form: Surelog puts
// the attribute on the port AND on the net it wraps, and the port's net
// never goes through import_net.  An unannotated port gets nothing.
module dut (a, b, y);
  (* mark_in *) input [3:0] a;
  input [3:0] b;
  (* mark_out = "x" *) output [3:0] y;
  (* mark_wire *) wire [3:0] t;
  assign t = a ^ b;
  assign y = t;
endmodule
