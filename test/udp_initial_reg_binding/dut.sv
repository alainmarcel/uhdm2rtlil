// The UDP shape is in udp_shape.sv, read only by test_structural.ys: the
// read itself is the gate (UH0718 "Illegal lhs of type wire").  The workflow
// reads this trivial DUT, because uhdm2rtlil does not lower UDP instances
// (the co-sim would compare an undriven output against the RTL latch).
module udp_initial_reg_binding(input a, output y);
  assign y = a;
endmodule
