// SystemVerilog wrapper around the VHDL core: the generic is passed down
// through two levels (overridden to 3, then restored to 8), and each operand
// is bit-reversed by a generate loop before the core and reversed back into
// the core's port order by a second loop -- a pass-through once elaborated.
module mixed_sv_genrev_vhdl_adder #(parameter int W = 8)
  (input logic clk, input logic [W-1:0] a, b,
   output logic [W-1:0] s, output logic co);
  mid #(.N(W)) u_mid (.clk(clk), .x(a), .y(b), .z(s), .c(co));
endmodule

module mid #(parameter int N = 3)
  (input logic clk, input logic [N-1:0] x, y,
   output logic [N-1:0] z, output logic c);
  logic [N-1:0] xr, yr, xb, yb, zr;
  for (genvar i = 0; i < N; i++) begin : g_rev
    assign xr[i] = x[N-1-i];
    assign yr[N-1-i] = y[i];
  end
  for (genvar i = 0; i < N; i++) begin : g_back
    assign xb[N-1-i] = xr[i];
    assign yb[i] = yr[N-1-i];
  end
  addreg_core #(.W(N)) u_core (.clk(clk), .a(xb), .b(yb), .s(zr), .co(c));
  assign z = {<<{ {<<{zr}} }};
endmodule
