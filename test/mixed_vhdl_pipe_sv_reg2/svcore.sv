// SV core: a two-stage pipelined multiply-accumulate step with sync reset.
module mac2_core (input  logic       clk, rst,
                  input  logic [3:0] a, b,
                  input  logic [7:0] c,
                  output logic [7:0] q,
                  output logic       vld);
  logic [7:0] prod, cq;
  logic       v1;
  always_ff @(posedge clk) begin
    if (rst) begin
      prod <= '0; cq <= '0; v1 <= 1'b0; q <= '0; vld <= 1'b0;
    end else begin
      prod <= a * b;
      cq   <= c;
      v1   <= 1'b1;
      q    <= prod + cq;
      vld  <= v1;
    end
  end
endmodule
