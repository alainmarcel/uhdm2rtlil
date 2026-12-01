// A generate LOOP that is the whole else arm of an if-generate, written
// without begin/end (LRM 27.5: still a generate block).  Surelog elaborated
// the loop body ONCE as a plain scope `arr` with the genvar unbound, so the
// reader saw one unindexed instance: black-parrot bp_tlb's gigapage entries
// (`if (els_1g_p == 0) ... else for (...) begin : mem_array_1g`) never
// existed and every gigapage translation read PPN 0 (bp_be_pipe_mem
// co-sim).  Fixed in Surelog #4348.
module dff4(input clk, input [3:0] d, output logic [3:0] q);
  always_ff @(posedge clk) q <= d;
endmodule

module dut #(parameter N = 3) (input clk, input [N-1:0][3:0] d,
                               output [N-1:0][3:0] q);
  if (N == 0) begin assign q = '0; end
  else
    for (genvar i = 0; i < N; i++)
      begin : arr
        dff4 r(.clk(clk), .d(d[i]), .q(q[i]));
      end
endmodule
