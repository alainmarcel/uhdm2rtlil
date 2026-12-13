// An SV time literal (120ns) overrides a VHDL TIME generic.  Verilog has no
// time-typed parameter; the literal is a real scaled to the time unit, and
// the mixed-language tools map it onto the VHDL physical type.
`timescale 1ns/1ps
module mixif_generic_time (input  logic       clk, rst,
                           output logic [3:0] cnt,
                           output logic       tick);
  tick_core #(.PERIOD(120ns)) u (.clk(clk), .rst(rst), .cnt(cnt), .tick(tick));
endmodule
