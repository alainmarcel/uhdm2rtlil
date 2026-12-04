// A register marked as an intended clock crossing.  `marked` captures one
// register of the other clock, straight: with the attribute it is recorded
// as waived.  `mixed` has the attribute too, but logic mixes the two clocks
// before it: still a finding.  `plain` has no attribute.
module cdcattr (input logic clk_a, clk_b, d, output logic q_marked, q_other, q_mixed, q_plain);
  logic a_q, a_q2, b_q;
  always_ff @(posedge clk_a) begin a_q <= d; a_q2 <= ~d; end
  always_ff @(posedge clk_b) b_q <= d;
  (* ASYNC_REG = "TRUE" *) logic marked;
  (* my_cdc *)             logic other;
  (* ASYNC_REG = "TRUE" *) logic mixed;
  logic plain;
  always_ff @(posedge clk_b) begin
    marked <= a_q;
    other  <= a_q2;
    mixed  <= a_q & b_q;
    plain  <= a_q2;
  end
  assign q_marked = marked;
  assign q_other  = other;
  assign q_mixed  = mixed;
  assign q_plain  = plain;
endmodule
