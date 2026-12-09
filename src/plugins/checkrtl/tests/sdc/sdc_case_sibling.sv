// A case-analysis constant that reaches a clock mux only through the output
// of a SIBLING instance: the mode goes down into u_sync, comes back up as
// `sm`, and only then selects the clock of u_mux (OpenTitan spi_device:
// `mubi4_test_true_strict(scanmode[i])` on the output of a prim_mubi4_sync).
module sdc_case_sibling_pass (input [3:0] a, output [3:0] b);
  assign b = a;
endmodule

module sdc_case_sibling_mux (input clk0_i, clk1_i, sel_i, output clk_o);
  assign clk_o = (sel_i & clk1_i) | (~sel_i & clk0_i);
endmodule

module sdc_case_sibling (input clk_main, clk_io, sck, input [3:0] scanmode_i,
                         input d, output logic q, output logic q2);
  logic [3:0] sm;
  sdc_case_sibling_pass u_sync (.a(scanmode_i), .b(sm));
  logic clk_spi;
  sdc_case_sibling_mux u_mux (.clk0_i(sck), .clk1_i(clk_io), .sel_i(sm == 4'h6), .clk_o(clk_spi));
  always_ff @(posedge clk_spi) q <= d;
  always_ff @(posedge clk_main) q2 <= q;
endmodule
