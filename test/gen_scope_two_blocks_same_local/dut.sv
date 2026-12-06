// Two unnamed always_comb blocks in one generate scope, each with a local of
// the same name (PeakRDL register blocks: Caliptra kv_reg).  Each local has
// its own wire: the second block's must not be copied back onto the first's.
module gen_scope_two_blocks_same_local(input logic [1:0] a, b, c, output logic [1:0] x, y, output logic p, q);
  for (genvar i = 0; i < 2; i++) begin
    always_comb begin
      automatic logic next_c;
      next_c = a[i];
      if (c[i]) next_c = b[i];
      x[i] = next_c;
    end
    always_comb begin
      automatic logic next_c;
      next_c = b[i];
      if (c[i]) next_c = ~a[i];
      y[i] = next_c;
    end
  end
  always_comb begin
    automatic logic t;
    t = a[0]; if (c[0]) t = b[1];
    p = t;
  end
  always_comb begin
    automatic logic t;
    t = a[1]; if (c[1]) t = b[0];
    q = t;
  end
endmodule
