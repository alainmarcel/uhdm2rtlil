// The same SV module at TWO DEPTHS with two different overrides: W = 3
// directly under the SV top, W = 9 under the VHDL level.  The two must be
// two different paramod copies (test_structural.ys counts them).
module mixxref_two_depths (input  logic [7:0] a, b,
                           output logic [7:0] y, z);
  lf_sv #(.W(3)) u_s (.a(a), .y(y));
  vdeep u_v (.a(b), .y(z));
endmodule
