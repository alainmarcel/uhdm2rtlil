// A synchronizer whose input the constraints cut (set_false_path -to, or
// set_max_delay -datapath_only -to) instead of declaring the clocks asynchronous.
module sdc_cut (input clk_a, input clk_b, input d, output logic q);
  logic a_reg;
  (* ASYNC_REG = "TRUE" *) logic [1:0] sync_reg;
  always_ff @(posedge clk_a) a_reg <= d;
  always_ff @(posedge clk_b) sync_reg <= {sync_reg[0], a_reg};
  assign q = sync_reg[1];
endmodule
