// BaseJump STL writes "this parameter must be set by the instance" as a
// string default: `parameter width_p = "inv"`.  Every instance overrides it,
// so the definition with its defaults is not part of the design.  Importing
// it anyway reads the string as a number ("inv" is 6909558): the loop below
// then ran 6.9 million times and the port was 4.8e13 bits wide -- read_uhdm
// ran out of time and memory, or hit the RTLIL width limit (BlackParrot:
// bsg_expand_bitmask, and 103 other files with the same convention).
//
// The default here is the one-character string "x" (120), so that a tool
// that does elaborate the defaults survives it; test_structural.ys checks
// that read_uhdm does not import the definition with them.
module expand #(parameter in_width_p = "x", expand_p = "x")
  (input  [in_width_p-1:0] i,
   output logic [(in_width_p*expand_p)-1:0] o);
  always_comb
    for (integer k = 0; k < in_width_p; k++)
      o[expand_p*k+:expand_p] = {expand_p{i[k]}};
endmodule

module dut (input logic [3:0] i, output logic [7:0] o, output logic [11:0] p);
  expand #(.in_width_p(4), .expand_p(2)) e2 (.i(i), .o(o));
  expand #(.in_width_p(4), .expand_p(3)) e3 (.i(i), .o(p));
endmodule
