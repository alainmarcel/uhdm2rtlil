// A sum / difference / product of SIZED literals is context-determined (LRM
// 11.6): `2'b11 + 2'b01` is 4 in a 4-bit context and 0 where it is
// self-determined.  Surelog folded it to the value 4 tagged 2 bits, which
// read_uhdm truncated to 0 in a `case` item and an `==` against a 4-bit
// selector (YosysHQ/yosys#6596).  UHDM#1272 keeps such an overflowing fold an
// operation; the reader then evaluates a typed parameter's RHS at its type's
// width, folds `+ - *` at the context width, and takes a boolean-context
// operand (a `?:` condition) at its own width.
module dut (input [3:0] s, input [1:0] a, b,
            output reg [1:0] o, output eq4, output t_const, output t_var,
            output [3:0] p, output [3:0] cat, output [3:0] w);
  always @* begin
    case (s)
      2'b11 + 2'b01: o = 2'd1;   // 4 at the case width
      2'b10 + 2'b11: o = 2'd2;   // 5
      default:       o = 2'd0;
    endcase
  end
  assign eq4     = (s == 2'b11 + 2'b01);
  assign t_const = (2'b11 + 2'b01) ? 1'b1 : 1'b0;   // 2-bit 0: false
  assign t_var   = (a + b) ? 1'b1 : 1'b0;           // self-determined 2 bits
  localparam [3:0] P = 2'b11 + 2'b01;               // 4
  assign p   = P;
  assign cat = {2'b10, 2'b11 + 2'b01};              // 4'b1000
  assign w   = 2'b11 + 2'b01;                       // 4
endmodule
