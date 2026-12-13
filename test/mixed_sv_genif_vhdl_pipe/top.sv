// A generate-if chain picks the instantiation: an extra output register
// stage only when EXTRA is set (it is not), a narrower core for small W.
module mixed_sv_genif_vhdl_pipe #(parameter int W = 6, parameter bit EXTRA = 0)
  (input logic clk, rst, input logic [W-1:0] a, b, c, output logic [W-1:0] y);
  logic [W-1:0] yc;
  if (W < 4) begin : g_small
    pipe2_core #(.W(4)) u (.clk(clk), .rst(rst), .a(4'(a)), .b(4'(b)), .c(4'(c)), .y());
    assign yc = '0;
  end else begin : g_norm
    pipe2_core #(.W(W)) u (.clk(clk), .rst(rst), .a(a), .b(b), .c(c), .y(yc));
  end
  if (EXTRA) begin : g_extra
    always_ff @(posedge clk) y <= yc;
  end else begin : g_direct
    assign y = yc;
  end
endmodule
