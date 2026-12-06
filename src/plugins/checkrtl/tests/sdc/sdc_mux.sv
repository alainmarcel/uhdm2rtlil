// Two declared clocks through a multiplexer in logic, a declared clock
// through a gate, and a clock the constraints do not have.
module sdc_mux (
  input  logic clk_a, clk_b, other, sel, en, d,
  output logic q, r, s
);
  logic cmux, gated;
  assign cmux  = sel ? clk_a : clk_b;
  assign gated = clk_a & en;
  always_ff @(posedge cmux)  q <= d;
  always_ff @(posedge gated) r <= d;
  always_ff @(posedge other) s <= d;
endmodule
