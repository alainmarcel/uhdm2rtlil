// The ivtest assign_op_after_cmp2 shape: read only by test_structural.ys
// (see dut.sv).  Reading it used to abort with
// `Assert offset + length <= size() failed`.
module dyn_partsel_compound_initial(output logic [7:0] q);
  logic [7:0] b = 8'h0;
  initial begin
    if (b == 0) begin
      b[b+:1] += 1;
    end
    q = b;
  end
endmodule
