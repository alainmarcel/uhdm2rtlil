// A crossing qualified by a synchronized request.  The formulation is safe
// only while the data is held: `data` loads on every cycle (not held),
// `held` loads with the request, `held2` is the same in two processes.
module cdc_not_held (
  input  logic clk_a, clk_b, rst_n, send,
  input  logic [7:0] d,
  output logic [7:0] captured, ok, ok2
);
  logic [7:0] cnt, data, held, held2_d, held2_q;
  logic req;
  always_ff @(posedge clk_a or negedge rst_n)
    if (!rst_n) begin cnt <= '0; data <= '0; req <= 1'b0; end
    else begin cnt <= cnt + 1'b1; data <= cnt; req <= cnt[3]; end
  always_ff @(posedge clk_a or negedge rst_n)
    if (!rst_n) held <= '0;
    else if (send) held <= d;
  always_comb begin
    held2_d = held2_q;
    if (send) held2_d = d;
  end
  always_ff @(posedge clk_a or negedge rst_n)
    if (!rst_n) held2_q <= '0;
    else        held2_q <= held2_d;

  logic r1, r2;
  always_ff @(posedge clk_b or negedge rst_n)
    if (!rst_n) begin r1 <= 1'b0; r2 <= 1'b0; end
    else begin r1 <= req; r2 <= r1; end

  always_ff @(posedge clk_b or negedge rst_n)
    if (!rst_n) captured <= '0;
    else if (r2) captured <= data;
  always_ff @(posedge clk_b or negedge rst_n)
    if (!rst_n) ok <= '0;
    else if (r2) ok <= held;
  always_ff @(posedge clk_b or negedge rst_n)
    if (!rst_n) ok2 <= '0;
    else if (r2) ok2 <= held2_q;
endmodule
