// An absolute upward reference (`top.mode`) read two levels below the root
// (#2060).  The definition view leaves `top` unbound; the reader threads the
// signal down through an input port on every module between the root and
// the reader.
module up_sv (input logic [7:0] a, output logic [7:0] y);
  assign y = top.mode ? a + 8'd9 : a ^ 8'h96;
endmodule

module mid (input logic [7:0] a, output logic [7:0] y);
  up_sv u_s (.a(a), .y(y));
endmodule

module top (input logic [7:0] a, input logic m, output logic [7:0] y);
  logic mode;
  assign mode = m;
  mid u_v (.a(a), .y(y));
endmodule
