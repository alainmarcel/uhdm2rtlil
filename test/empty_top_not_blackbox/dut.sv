// The black-box shapes are in blackbox_shape.sv, read only by
// test_structural.ys: an empty top's outputs are undriven, which the
// workflow's co-sim reports as vacuous.
module empty_top_not_blackbox(input a, output y);
  assign y = ~a;
endmodule
