// SystemVerilog instantiating a VHDL entity: by name with a generic
// override, by position with the generic default, and in a generate loop.
module sv_and(input logic a, b, output logic y);
  assign y = a & b;
endmodule

module sv_top(input logic clk, rst_n, input logic [7:0] d8, input logic [3:0] d4,
              output logic [7:0] q8, r8, output logic [3:0] q4, r4,
              output logic [1:0][3:0] qg, output logic y);
  logic z0, z1;
  vreg #(.W(8)) u_named (.clk(clk), .rst_n(rst_n), .d(d8), .q(q8), .qr(r8), .z(z0));
  vreg u_pos (clk, rst_n, d4, q4, r4, z1);
  for (genvar i = 0; i < 2; i++) begin : g
    vreg #(.W(4)) u (.clk(clk), .rst_n(rst_n), .d(d4 ^ 4'(i)), .q(qg[i]), .qr(), .z());
  end
  sv_and u_and (.a(z0), .b(z1), .y(y));
endmodule
