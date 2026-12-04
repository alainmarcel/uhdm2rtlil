module demo (input  logic        clk, rst_n, srst, en, tm,
             input  logic [15:0] a, b,
             input  logic [3:0]  sel,
             output logic [15:0] y,
             output logic        hit_o, half_o);
  logic        magic;          // 16-bit compare: 1 once in 65536 patterns
  logic [15:0] cnt, masked;
  logic        rare_q, div, gclk, neg_q, mode;
  logic [7:0]  spare;          // never read
  logic        floating;       // never driven

  assign magic  = (a == 16'hCAFE);
  assign masked = b + 16'd3;

  always_ff @(posedge clk or negedge rst_n)
    if (!rst_n) begin cnt <= '0; rare_q <= 1'b0; div <= 1'b0; end
    else begin
      if (en) cnt <= cnt + 16'd1;
      rare_q <= magic & (sel == 4'hF);
      div    <= ~div;
    end

  assign gclk = clk & en;                           // gate with no latch
  always_ff @(posedge gclk) spare <= a[7:0];
  always_ff @(posedge div)  half_o <= b[0];         // divided clock
  always_ff @(negedge clk)  neg_q <= a[1] ^ floating;   // other edge
  always_ff @(posedge clk)  if (srst) mode <= 1'b0; else mode <= neg_q;  // sync reset

  always_comb begin
    y = a ^ b;
    if (magic)  y = masked;
    if (rare_q) y = cnt;
    if (mode)   y[0] = 1'b1;
  end
  assign hit_o = magic;
endmodule
