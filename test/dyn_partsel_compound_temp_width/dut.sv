// A compound assignment to an indexed part-select with a DYNAMIC base,
// `a[a+:1] += 1`.  extract_assigned_signals records a dynamic-index write
// with NO LHS expression (the whole signal is the target), so an initial
// block's comb path sized the signal's `$0\a` temp from an empty SigSpec --
// ZERO bits -- and the per-slot write into it asserted
// `offset + length <= size()` (ivtest assign_op_after_cmp2).  The temp is
// now sized from the signal's wire.
//
// This DUT gates the VALUE of the statement (always_comb).  The crash shape,
// an initial block, lives in initial_crash.sv and is only READ by
// test_structural.ys: its value is not checked, because the comb path lowers
// that block to latches with an X result (read_verilog gives an
// unconstrained value for it too) -- a separate limitation of initial-block
// lowering, which would also poison this test's equivalence and co-sim.
module dyn_partsel_compound_temp_width(input logic [7:0] in,
                                       output logic [7:0] y);
  logic [7:0] a;
  always_comb begin
    a = in;
    if (a < 8) a[a[2:0]+:1] += 1;
    y = a;
  end
endmodule
