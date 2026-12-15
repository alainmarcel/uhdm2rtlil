// povik/sv-elab#157 (open): Indeterminate loop unrolling on loops with internal control flow
// https://github.com/povik/sv-elab/issues/157
// Code block(s) from the issue (variant v2); harvested by test/sv_elab_issues/harvest.py

// ---- b0.sv
module top(input [7:0] a, output reg [2:0] n);
  reg [2:0] i;
  reg done;
  always @* begin
    done = 0;
    n = 7;
    for (i = 6; done == 0; i = i - 1) begin
      if (a[i+1] != a[i]) begin
        n = 6 - i;
        done = 1;
      end else if (i == 0) begin
        n = 7;
        done = 1;
      end
    end
  end
endmodule

