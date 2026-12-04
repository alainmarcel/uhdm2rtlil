module testability (input logic clk, rst_n, input logic [15:0] a, b, input logic [3:0] sel, input logic en,
            output logic [15:0] y, output logic hit_o, output logic par);
  logic        magic;      // a 16-bit compare: almost never 1
  logic [15:0] cnt;
  logic        rare_q;
  logic [15:0] masked;     // seen only when magic is 1
  logic [15:0] plain;
  assign magic  = (a == 16'hCAFE);
  assign plain  = a ^ b;
  assign masked = b + 16'd3;
  always_ff @(posedge clk or negedge rst_n)
    if (!rst_n) begin cnt <= '0; rare_q <= 1'b0; end
    else begin
      if (en) cnt <= cnt + 16'd1;
      rare_q <= magic & (sel == 4'hF);
    end
  always_comb begin
    y = plain;
    if (magic) y = masked;
    if (rare_q) y = cnt;
  end
  assign hit_o = magic;
  assign par   = ^plain;
endmodule
