// An instance port whose actual is narrower or wider than the port is
// IMPLICITLY resized (by `hierarchy`, or by the reader's narrow-output
// widening); an explicit pad / cast in the source is not.  read_uhdm marks the
// implicit ones with `(* uhdm_port_resized = "<port>:<actual width> ..." *)`
// so checkrtl's portwidth rule can skip the explicit ones (#1843).
module sub #(parameter W = 16) (input logic [W-1:0] offset, input logic [3:0] s,
                                output logic [W-1:0] y, output logic [3:0] z);
  assign y = offset + 1;
  assign z = s;
endmodule
module dut (input logic [4:0] x, input logic signed [2:0] sx,
            output logic [15:0] y1, y2, y4, output logic [7:0] w,
            output logic [3:0] z1, z2, z4, output logic [1:0] z3);
  sub u_explicit (.offset({11'b0, x}), .s(4'(sx)), .y(y1), .z(z1));
  sub u_implicit (.offset(x), .s(sx), .y(y2), .z(z2));
  sub #(.W(8)) u_out (.offset(8'h34), .s(4'h3), .y(w), .z(z3));
  // Both kinds on ONE cell: `offset` padded explicitly, `s` implicitly.
  sub u_mixed (.offset({11'b0, x}), .s(sx), .y(y4), .z(z4));
endmodule
