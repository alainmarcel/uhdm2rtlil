// SV (case-sensitive) instantiates the upper-case VHDL entity by its folded
// lower-case name and ports.
module mixif_case_vhdl_entity (input  logic [7:0] d_in,
                               input  logic [2:0] amt,
                               output logic [7:0] d_out);
  shift_core u (.d_in(d_in), .amt(amt), .d_out(d_out));
endmodule
