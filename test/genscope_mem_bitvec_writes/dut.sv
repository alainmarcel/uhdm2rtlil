// Generate-loop clocked processes that write a MEMORY element (p[i], with a
// dynamic read elsewhere) and a BIT of a shared vector (v[i]).  The
// memory-write branch of import_always_ff's simple if/else path created a
// `$0\v[1:0]` temp for every regular signal before falling back to the
// generic path; the temps were dead and named without the generate scope,
// so the second iteration re-added `$0\v[1:0]` and the read aborted on
// `count_id(id) == 0` (GHDL issue301 ram_ctrl, once its VHDL processes
// were classified as clocked).
module dut(input clk, input rst, input [1:0] d, input s, output logic [1:0] v, output logic [6:0] q);
  logic [6:0] p [1:0];
  for (genvar i = 0; i < 2; i++) begin : g
    always @(posedge clk)
      if (rst) begin v[i] <= 1'b0; p[i] <= '0; end
      else begin v[i] <= d[i] ^ v[i]; p[i] <= p[i] - 1; end
  end
  always @(posedge clk) q <= p[s];
endmodule
