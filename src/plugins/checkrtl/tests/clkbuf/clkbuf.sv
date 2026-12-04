// A clock that goes through black box cells of a vendor library: a buffer
// (one input: the same clock) and a clock multiplexer (the clocks of all
// its inputs).  `q_buf` is in the domain of `clk`: no crossing from `r`.
// `q_mux` is on a clock made of both clocks: a crossing.
(* blackbox *) module BUFG (input I, output O); endmodule
(* blackbox *) module BUFGMUX (input I0, I1, S, output O); endmodule
module clkbuf (input logic clk, clk2, sel, d, output logic q_buf, q_mux, q2);
  logic r, cb, cm;
  always_ff @(posedge clk) r <= d;
  BUFG u_buf (.I(clk), .O(cb));
  always_ff @(posedge cb) q_buf <= r;
  BUFGMUX u_mux (.I0(clk), .I1(clk2), .S(sel), .O(cm));
  always_ff @(posedge cm) q_mux <= r;
  always_ff @(posedge clk2) q2 <= d;
endmodule
