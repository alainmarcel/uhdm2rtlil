// read_verilog's black-box rule: a module whose body is nothing but its
// ports (and a `specify` block) is a black box; any internal declaration
// makes it an ordinary module.  `empty_top` (ivtest pr1695257's shape:
// registers declared, a specify block, no logic) was marked blackbox, and
// `hierarchy -auto-top` found no top at all ("Design has no top module").
// The port-only `stub` stays a black box.
module stub(input a, output y);
endmodule

module empty_top(input CL, input [3:0] D, output [3:0] Q);
  reg WENreg;
  reg ICGFlag;
  specify
    (CL *> Q) = (1.0, 1.0);
  endspecify
endmodule

module user(input a, output y);
  stub u(.a(a), .y(y));
endmodule
