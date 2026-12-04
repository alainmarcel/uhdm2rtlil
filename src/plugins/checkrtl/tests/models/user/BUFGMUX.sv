// A user model that replaces the built-in BUFGMUX: a plain multiplexer with
// a synchronized select (what a design that qualifies the select elsewhere
// may choose to say).
module BUFGMUX #(parameter CLK_SEL_TYPE = "SYNC") (input logic I0, I1, S, output logic O);
  logic s0_m, s0;
  always_ff @(posedge I0) begin s0_m <= S; s0 <= s0_m; end
  assign O = s0 ? I1 : I0;
endmodule
