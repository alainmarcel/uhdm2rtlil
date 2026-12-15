// An operation connected to a WIDER input port is context-determined by the
// port (LRM 23.3.3.7 / 11.6), like the RHS of an assignment to it:
//   .x(p + q) on a 4-bit port keeps the carry of 2-bit operands,
//   .x(~p)    inverts four bits, not two zero-extended.
// read_uhdm imported the actual self-determined and zero-extended it
// (YosysHQ/yosys#6629, where read_verilog has the same bug).  A concatenation
// stays self-determined; an output port's actual is an lvalue.
module pass #(parameter W = 4) (input [W-1:0] x, output [W-1:0] y);
  assign y = x;
endmodule
module dut (input [1:0] p, input [1:0] q, input [2:0] s,
            output [3:0] y_sum, output [3:0] y_not, output [3:0] y_cat,
            output [5:0] y_mix, output [3:0] r);
  pass u1 (.x(p + q),   .y(y_sum));
  pass u2 (.x(~p),      .y(y_not));
  pass u3 (.x({p, q}),  .y(y_cat));
  pass #(.W(6)) u4 (.x((s << 2) - p), .y(y_mix));
  assign r = p + q;
endmodule
