// The SV leaf: W only changes values, so a lost override shows up as a
// wrong value; t is an internal signal for hierarchical references.
module lf_sv #(parameter int W = 4)
              (input  logic [7:0] a,
               output logic [7:0] y);
  logic [7:0] t;
  assign t = a ^ 8'(W * 17);
  assign y = t + 8'(W);
endmodule

module ref_top (input  logic [7:0] a,
   output logic [7:0] y);
  lf_sv #(.W(7)) u_s (.a(a), .y(y));
endmodule
