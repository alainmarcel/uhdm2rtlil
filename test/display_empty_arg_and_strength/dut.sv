// Two $display shapes that stopped the read once format strings were parsed
// (the shapes are in display_shapes.sv, read only by test_structural.ys):
//  * an argument that cannot be imported is an EMPTY SigSpec, and a 0-bit
//    integer made Fmt::parse_verilog compute its field width from
//    setBit(size - 1) -- an endless division of a SIZE_MAX-bit number
//    (ivtest constfunc14, pr2835632b hit the 30 s sv-tests timeout);
//  * `%v` (signal strength) is a format $print cannot represent, and it
//    aborted the read (ivtest test_nmos, vvp_scalar_value).
module display_empty_arg_and_strength(input a, output y);
  assign y = a;
endmodule
