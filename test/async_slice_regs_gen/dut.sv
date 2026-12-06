// One async-reset always_ff per generate iteration, each writing ONE bit of
// the same vector -- the shape of generated register blocks (PeakRDL).  Each
// block used to get a temp as wide as all of `q` plus a full-width hold
// default: N*N bits, minutes and 16 GB at N = 15000 (issue #1842).
module dut #(parameter N = 8) (input logic clk, input logic arst_n,
                               input logic [N-1:0] in, output logic [N-1:0] q);
  for (genvar i = 0; i < N; i++) begin : g
    always_ff @(posedge clk or negedge arst_n)
      if (!arst_n) q[i] <= 1'b0;
      else         q[i] <= in[i];
  end
endmodule
