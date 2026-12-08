// $bits of an interface PORT member feeding the parameter of an inner
// instance of the SAME interface type (wireguard-fpga axis_async_fifo_adapter,
// issue #1921): measuring the inner instance member re-entered the same
// $bits call through the substituted parameter and read_uhdm overflowed its
// stack.  The data must still pass through unchanged.
interface bus_if #(parameter int KEEP_W = 8) (input logic clk);
  logic [KEEP_W-1:0] tkeep;
  modport s (input clk, input tkeep);
  modport m (input clk, output tkeep);
endinterface

module adapter (bus_if.s s_bus, bus_if.m m_bus);
  localparam int S_KEEP = $bits(s_bus.tkeep);
  localparam int M_KEEP = $bits(m_bus.tkeep);
  localparam bit EXPAND = M_KEEP > S_KEEP;
  localparam int KEEP_WIDTH = EXPAND ? M_KEEP : S_KEEP;
  bus_if #(.KEEP_W(KEEP_WIDTH)) inner (.clk(s_bus.clk));
  assign inner.tkeep = s_bus.tkeep;
  assign m_bus.tkeep = inner.tkeep;
endmodule

module dut (input logic clk, input logic [3:0] i, output logic [3:0] o);
  bus_if #(.KEEP_W(4)) a (.clk(clk));
  bus_if #(.KEEP_W(4)) b (.clk(clk));
  assign a.tkeep = i;
  adapter u (.s_bus(a), .m_bus(b));
  assign o = b.tkeep;
endmodule
