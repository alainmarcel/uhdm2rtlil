// The SV leaf: W only changes values, so a lost override shows up as a
// wrong value; t is an internal signal for hierarchical references.
module lf_sv #(parameter int W = 4)
              (input  logic [7:0] a,
               output logic [7:0] y);
  logic [7:0] t;
  assign t = a ^ 8'(W * 17);
  assign y = t + 8'(W);
endmodule

module ref_top (input  logic [7:0] a, b,
                output logic [7:0] y, z);
  lf_sv #(.W(3)) u_s (.a(a), .y(y));
  lf_sv #(.W(9)) u_d (.a(b), .y(z));
endmodule
