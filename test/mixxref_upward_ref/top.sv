// The SV top drives `mode`, which the SV leaf two levels down (below a
// VHDL level) reads by an absolute upward reference.
module mixxref_upward_ref (input  logic [7:0] a,
                           input  logic       m,
                           output logic [7:0] y);
  logic mode;
  assign mode = m;
  vup u_v (.a(a), .y(y));
endmodule
