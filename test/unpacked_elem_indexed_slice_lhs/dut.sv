// `a[k][lo +: w]` on the left: an element of an unpacked array, then a slice
// of it (issue #1748, openc910 plic_32to1_arb).  The slice was also read as a
// second INDEX over the whole array: a spurious "Indexed part-select ... is
// outside unpacked array" warning per assignment.
module dut #(parameter ECH = 4, ID = 10, N = 3) (input logic [ECH*N*ID-1:0] in_id,
                                               output logic [N*ID-1:0] o [ECH]);
  for (genvar k = 0; k < ECH; k = k + 1) begin : gk
    for (genvar j = 0; j < N; j = j + 1) begin : gj
      assign o[k][j*ID+:ID] = in_id[(ECH*j+k)*ID+:ID];
    end
  end
endmodule
