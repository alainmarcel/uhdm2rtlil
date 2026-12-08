// Issue 1923: the P register of a multiplier (eduBOS5).  No reset, loaded
// from the product alone on the first step and accumulated on the next ones,
// under conditions that come from reset registers only.  The adder is on the
// data path: `p_q[0]` reaches the higher bits through the carry, and that is
// not a decision.
module xctrlacc_mul (input  logic clk, input logic rst, input logic ce, input logic [1:0] z,
          input  logic [33:0] m_in, output logic [47:0] p);
  logic [1:0]  z_q;   // control: reset
  logic        ce_q;  // control: reset
  logic [47:0] p_q;   // data: no reset (the accumulator)
  always_ff @(posedge clk)
    if (rst) begin z_q <= 2'd0; ce_q <= 1'b0; end
    else     begin z_q <= z;    ce_q <= ce;   end
  always_ff @(posedge clk)
    if (ce_q)
      case (z_q)
        2'd1:    p_q <= p_q + 48'(m_in);
        2'd2:    p_q <= ($signed(p_q) >>> 17) + 48'(m_in);
        default: p_q <= 48'(m_in);          // first step: the product alone
      endcase
  assign p = p_q;
endmodule

// The four forms of the issue, one register each.
module xctrlacc_rows (input logic clk, input logic rst, input logic ce, input logic [1:0] z,
                      input logic [33:0] m_in, output logic [47:0] p1, p2, p3, p4);
  logic [1:0] z_q;
  logic       ce_q;
  always_ff @(posedge clk)
    if (rst) begin z_q <= 2'd0; ce_q <= 1'b0; end
    else     begin z_q <= z;    ce_q <= ce;   end
  always_ff @(posedge clk)
    if (ce_q) begin
      p1 <= p1 + 48'(m_in);
      p2 <= ($signed(p2) >>> 17) + 48'(m_in);
      p3 <= $signed(p3) >>> 17;
      p4 <= (z_q == 2'd1) ? p4 + 48'(m_in) : 48'(m_in);
    end
endmodule

module xctrlacc (input logic clk, input logic rst, input logic ce, input logic [1:0] z,
                 input logic [33:0] m_in, output logic [47:0] p, p1, p2, p3, p4);
  xctrlacc_mul  u_mul  (.*);
  xctrlacc_rows u_rows (.*);
endmodule
