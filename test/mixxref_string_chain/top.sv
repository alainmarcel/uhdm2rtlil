// A STRING override relayed SV -> VHDL -> SV ("SUB").
module mixxref_string_chain (input  logic [7:0] a, b,
                             output logic [7:0] y);
  vstr #(.MODE("SUB")) u_v (.a(a), .b(b), .y(y));
endmodule
