// Every signal reaches the VHDL core through a chain of continuous
// assignments, a generate-built copy and an interconnect-style alias
// through a pass-through submodule.
module thru #(parameter int W = 1) (input logic [W-1:0] i, output logic [W-1:0] o);
  assign o = i;
endmodule

module mixed_sv_alias_chain_vhdl_lfsr (input logic clk, ld, input logic [7:0] seed, din,
                                       output logic [7:0] q);
  wire [7:0] s1, s2, d1, q1;
  wire c1, l1;
  assign c1 = clk;
  assign l1 = ld;
  thru #(8) t_s (.i(seed), .o(s1));
  for (genvar i = 0; i < 8; i += 2) begin : g
    assign s2[i +: 2] = s1[i +: 2];
  end
  thru #(.W(8)) t_d (din, d1);
  lfsr_core u (.clk(c1), .ld(l1), .seed(s2), .din(d1), .q(q1));
  thru #(8) t_q (.i(q1), .o(q));
endmodule
