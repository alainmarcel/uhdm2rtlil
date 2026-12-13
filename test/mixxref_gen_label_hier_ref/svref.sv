// The SV leaf: W only changes values, so a lost override shows up as a
// wrong value; t is an internal signal for hierarchical references.
module lf_sv #(parameter int W = 4)
              (input  logic [7:0] a,
               output logic [7:0] y);
  logic [7:0] t;
  assign t = a ^ 8'(W * 17);
  assign y = t + 8'(W);
endmodule

module ref_top (input  logic [31:0] a,
                output logic [31:0] y,
                output logic [7:0]  t2);
  for (genvar i = 0; i < 4; i++) begin : g
    lf_sv u_s (.a(a[8*i +: 8]), .y(y[8*i +: 8]));
  end
  assign t2 = g[2].u_s.t;
endmodule
