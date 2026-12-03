// A block-local variable written and then read in the SAME `if` arm of a
// clocked block (issue #1741, ibex_tracer's `fh = $fopen(...); file_handle
// <= fh;`).  The read saw the value from before the arm, so `handle <= fh`
// registered the old value, looked like a hold and lost its update.
module dut (input logic clk, input logic [7:0] d, output logic [7:0] q);
  logic [7:0] handle;
  always @(posedge clk) begin
    logic [7:0] fh;
    fh = handle;
    if (fh == 8'h0) begin
      fh = d;
      handle <= fh;
    end
    q <= fh;
  end
endmodule
