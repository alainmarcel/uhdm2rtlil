// A synchronous-reset always_ff of non-blocking writes, one register not
// reset (issue #1765): it must keep the `switch` on the reset inside the
// process, as read_verilog does.  The SSA path (meant for blocks that mix
// blocking writes) lowered it to $mux cells outside the process: the same
// function, but the synchronous reset checkrtl and synthesis read was gone.
module dut (output logic q2, input logic d, clk, rst_n);
  logic q1;
  always_ff @(posedge clk) if (!rst_n) q1 <= 1'b0; else begin q1 <= d; q2 <= q1; end
endmodule
