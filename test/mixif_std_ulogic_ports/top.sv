// SV `wire` / `logic` bind to VHDL unresolved STD_ULOGIC ports.
module mixif_std_ulogic_ports (input  wire        clk,
                               input  wire  [7:0] d,
                               output logic [7:0] q,
                               output wire        odd);
  ul_core u (.clk(clk), .d(d), .q(q), .odd(odd));
endmodule
