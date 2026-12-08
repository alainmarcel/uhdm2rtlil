// An interface instance declared INSIDE a generate loop with ports of its own,
// `bus_if to_sbuff (.clk(from_dpe.clk), .rst(from_dpe.rst))` (wireguard-fpga
// dpe_demux): its port connections were never imported, so the child it
// feeds got an undriven clk and rst.
interface bus_if (input logic clk, input logic rst);
  logic [7:0] tdata;
  modport s (input clk, input rst, input tdata);
  modport m (input clk, input rst, output tdata);
endinterface
module reg1 (bus_if.s s_axis, output logic [7:0] q);
  logic clk;
  assign clk = s_axis.clk;
  logic rst;
  assign rst = s_axis.rst;
  always_ff @(posedge clk) q <= rst ? '0 : s_axis.tdata;
endmodule
module demux (bus_if.s from_dpe, output logic [7:0] q [2]);
  for (genvar p = 0; p < 2; p++) begin : g_out
    bus_if to_sbuff (.clk(from_dpe.clk), .rst(from_dpe.rst));
    assign to_sbuff.tdata = from_dpe.tdata + 8'(p);
    reg1 u_reg (.s_axis(to_sbuff), .q(q[p]));
  end
endmodule
module dut (input logic clk, rst, input logic [7:0] d, output logic [7:0] q0, q1);
  bus_if src (.clk(clk), .rst(rst));
  assign src.tdata = d;
  logic [7:0] q [2];
  demux u_demux (.from_dpe(src), .q(q));
  assign q0 = q[0];
  assign q1 = q[1];
endmodule
