// `$bits(port.member)` where the member is declared over a TYPE PARAMETER of
// the interface (`user_t u;`, bound to a 7-bit struct), reached through a
// pass-through port (wireguard-fpga axis_fifo's USER_WIDTH = $bits(s_axis.tuser)).
// Surelog measured it at the default `logic` -- 1 bit -- until
// chipsalliance/Surelog#4391.
interface bif #(parameter int W = 8, parameter type user_t = logic) (input logic clk);
  logic [W-1:0] d; user_t u;
  modport s (input d, input u);
  modport m (output d, output u);
endinterface
module fifo #(parameter int DEPTH = 4) (bif.s s_axis, output logic [31:0] uw, output logic [31:0] dw);
  localparam int USER_WIDTH = $bits(s_axis.u);
  localparam int DW = $bits(s_axis.d);
  assign uw = USER_WIDTH;
  assign dw = DW;
endmodule
module mid (bif.s inp, output logic [31:0] uw, dw);
  fifo #(.DEPTH(8)) u_fifo (.s_axis(inp), .uw(uw), .dw(dw));
endmodule
module dut (input logic clk, output logic [31:0] uw, dw);
  typedef struct packed { logic a; logic [5:0] b; } tu_t;
  bif #(.W(16), .user_t(tu_t)) b (.clk(clk));
  mid u_mid (.inp(b), .uw(uw), .dw(dw));
endmodule
