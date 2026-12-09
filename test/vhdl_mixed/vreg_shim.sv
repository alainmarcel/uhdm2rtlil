// Stands in for the VHDL entity `vreg` on the REFERENCE side: picks the
// GHDL-synthesized netlist (ghdl_ref.v) built for the generic value the
// SystemVerilog top asks for.
module vreg #(parameter int W = 4)
  (input logic clk, rst_n, input logic [W-1:0] d,
   output logic [W-1:0] q, qr, output logic z);
  if (W == 8) begin : g8
    vreg_w8 u (.clk(clk), .rst_n(rst_n), .d(d), .q(q), .qr(qr), .z(z));
  end else begin : g4
    vreg_w4 u (.clk(clk), .rst_n(rst_n), .d(d), .q(q), .qr(qr), .z(z));
  end
endmodule
