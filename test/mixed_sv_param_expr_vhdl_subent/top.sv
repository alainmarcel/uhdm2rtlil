// The generics are expressions on the wrapper's parameters (a product that
// is divided back, a $clog2 round trip).
module mixed_sv_param_expr_vhdl_subent #(parameter int LANES = 3, parameter int LW = 5)
  (input logic [LANES*LW-1:0] v, output logic [LANES*LW-1:0] a);
  localparam int TOTAL = LANES * LW;
  absv_core #(.LANES(TOTAL / LW), .LW(2 ** $clog2(LW) - (2 ** $clog2(LW) - LW)))
    u (.v(v), .a(a));
endmodule
