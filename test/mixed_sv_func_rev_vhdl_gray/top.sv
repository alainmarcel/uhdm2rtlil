// SystemVerilog functions that reverse a vector are applied twice on
// the way in and on the way out; a function with an output argument
// returns the second operand untouched.
module mixed_sv_func_rev_vhdl_gray #(parameter int W = 9)
  (input logic [W-1:0] b, g, output logic [W-1:0] gb, bg);
  function automatic logic [W-1:0] rev(input logic [W-1:0] v);
    for (int i = 0; i < W; i++) rev[i] = v[W-1-i];
  endfunction
  function automatic logic [W-1:0] pass(input logic [W-1:0] v, output logic [W-1:0] o);
    o = rev(v);
    return rev(o);
  endfunction
  logic [W-1:0] t, o1, gbr;
  always_comb t = pass(g, o1);
  gray_core #(.W(W)) u (.b(rev(rev(b))), .g(t), .gb(gbr), .bg(bg));
  assign gb = rev(rev(gbr));
endmodule
