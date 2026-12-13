// A parameter CHAIN across languages with an expression at each level:
// SV P = 3  ->  VHDL N = 2*P = 6  ->  SV W = N + 1 = 7.
module mixxref_chain_sv_vhdl_sv (input  logic [6:0] a, b,
                                 output logic [6:0] s,
                                 output logic       co);
  localparam int P = 3;
  vchain #(.N(2 * P)) u_v (.a(a), .b(b), .s(s), .co(co));
endmodule
