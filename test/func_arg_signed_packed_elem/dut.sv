// A packed-array ELEMENT of a signed array is unsigned (LRM 7.4.1), so
// passing `a[1]` to a wider signed formal must ZERO-extend it.  The reader
// took the argument's signedness from the first chunk's wire (the signed
// `a`) and sign-extended a constant-index element: f(3'b111) read 8'hff.
// A variable index went through a $shiftx temp and was right by accident.
// (MikePopoloski/slang#1154 in the slang-issues sweep: a popcount of 3'b111
// summed eight ones and truncated to 0.)
function signed [7:0] f(input signed [7:0] x);
  f = x;
endfunction

module dut(input signed [1:0][2:0] a, input i,
           output logic [7:0] y_const, output logic [7:0] y_var,
           output logic [7:0] y_whole);
  logic signed [2:0] s;
  assign s = a[0];
  assign y_const = f(a[1]);
  assign y_var   = f(a[i]);
  assign y_whole = f(s);        // a whole signed wire still sign-extends
endmodule
