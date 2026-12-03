// `$value$plusargs` in an initial block (issue #1744, ibex_tracer): synthesis
// gives no plusargs, so the call is 0 and the else arm sets the init value.
// The call was unhandled and the block became a CONTINUOUS process that
// assigned `enable` on one branch only -- a latch.
module dut (input logic clk, input logic d, output logic q);
  logic enable;
  initial begin
    if ($value$plusargs("en=%b", enable)) begin
      if (enable == 1'b0) $display("disabled");
    end else begin
      enable = 1'b1;
    end
  end
  always_ff @(posedge clk) if (enable) q <= d;
endmodule
