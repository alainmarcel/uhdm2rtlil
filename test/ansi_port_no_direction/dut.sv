// ANSI ports without a direction keyword (LRM 23.2.2.3 examples): the first
// defaults to inout and later ones inherit the previous direction, each with
// its own data type.  Surelog took `[5:0] x`, `wire y` and `integer y` for
// interface ports ("Undefined type"; hdlconvertor std2017 p705).
module mh19(output signed [5:0] x, integer y);
  assign x = -6'sd3;
  assign y = 32'h12345;
endmodule

module dut(output signed [5:0] ox, output integer oy);
  mh19 u(.x(ox), .y(oy));
endmodule
