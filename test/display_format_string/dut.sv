// The FORMAT of a $display / $write: the string literal is the format
// (Fmt::parse_verilog takes it from the first STRING argument), and its
// escape sequences are decoded.  read_uhdm passed the literal as an INTEGER
// argument -- the format's ASCII bytes printed as one decimal number,
// `{56:> 17d-u}{8:> 3d-u}` for `$write("a=%0d<TAB>", a)` -- and, once that
// was fixed, kept `\t` as a backslash and a `t`.
module display_format_string(input [7:0] a);
  always @* $write("a=%0d\tb=%h", a, a);
endmodule
