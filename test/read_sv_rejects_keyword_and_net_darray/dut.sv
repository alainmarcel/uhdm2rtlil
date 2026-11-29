// read_sv must REJECT two illegal declarations (sv-tests should-fail rows):
// a reserved keyword naming a variable (keyword_small / _this / ...) and a
// net with a dynamic dimension (ivtest net_darray_fail).  The shapes are in
// illegal_decls.sv, which only test_structural.ys reads
// (with `logger -expect`); the workflow reads this trivial DUT.
module read_sv_rejects_keyword_and_net_darray(input a, output y);
  assign y = a;
endmodule
