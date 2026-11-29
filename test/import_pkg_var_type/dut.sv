// A package VARIABLE imported by name (`import p1::word;`) whose type is a
// package typedef that is NOT imported.  Surelog looked the type up in the
// importing module ("Undefined type "word_t"") and every member reference
// (`word.low`) then failed to resolve (ivtest sv_package4).
package p1;
  typedef struct packed {
    logic [7:0] high;
    logic [7:0] low;
  } word_t;
  word_t word;
endpackage

module import_pkg_var_type(input logic [7:0] a, output logic [15:0] o);
  import p1::word;
  always_comb begin
    word.high = a;
    word.low = ~a;
    o = word;
  end
endmodule
