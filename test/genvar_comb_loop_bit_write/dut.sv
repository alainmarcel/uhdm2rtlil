// An always_comb per generate iteration writes ITS bit `fault[c]` inside a
// for loop over another variable (issue #1746, ibex_pmp's access_fault).  The
// write was widened to the whole vector, so every process copied and updated
// all of `fault`: one driver per process on every bit.
module dut #(parameter N = 2, R = 3) (input logic [N-1:0] m, input logic [N*R-1:0] hit,
            input logic [R-1:0] perm, output logic [N-1:0] err);
  logic [N-1:0] fault;
  for (genvar c = 0; c < N; c++) begin : g
    always_comb begin
      fault[c] = m[c];
      for (int r = R-1; r >= 0; r--) begin
        if (hit[c*R+r]) fault[c] = m[c] ? perm[r] : ~perm[r];
      end
    end
    assign err[c] = fault[c];
  end
endmodule
