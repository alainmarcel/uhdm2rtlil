// SV leaves a VHDL input UNCONNECTED (.en()) so its VHDL default ('1')
// applies, and leaves an output unconnected (.nz()).
module mixif_open_port_default (input  logic       clk,
                                input  logic [7:0] d,
                                output logic [7:0] q);
  en_mid u (.clk(clk), .en(), .d(d), .q(q), .nz());
endmodule
