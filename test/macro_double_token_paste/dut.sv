// MikePopoloski/slang#2160: consecutive token-paste operators in a macro body
`define CONN(port, sig, add_suffix, BUS_WIDTH) .port(sig``add_suffix````BUS_WIDTH``)
module sub (input logic [1:0] p, output logic [1:0] o);
  assign o = p;
endmodule
module top(input logic [1:0] s_tmp, output logic [1:0] o);
  sub u (`CONN(p, s, _tmp, [1:0]), .o(o));
endmodule
