// $bits of a $unit (file-scope) enum typedef, through a macro, in a parameter-port
// localparam (BlackParrot's *_pkt_width, issue #1747).  The header is included
// by a.sv first, so here its include guard skips it; Surelog then leaves a
// typespec-less net named after the typedef on module b's definition.  It was
// imported as a 1-bit wire and $bits() read THAT: pkt_width_lp came out 5
// instead of 6 and the ports were resized.
`include "defs.svh"
module b #(parameter w_p = 4
  `declare_widths(w_p)
  ) (input logic [pkt_width_lp-1:0] i, output logic [pkt_width_lp-1:0] o);
  assign o = ~i;
endmodule
module top (input logic [1:0] x, output logic [1:0] y, input logic [5:0] i, output logic [5:0] o);
  a ua (.x, .y);
  b #(.w_p(4)) ub (.i, .o);
endmodule
