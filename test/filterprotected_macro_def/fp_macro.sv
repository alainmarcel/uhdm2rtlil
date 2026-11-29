// A macro DEFINED inside a `synthesis translate_off` region does not exist
// for read_sv (-filterprotected): fx68k defines SIMULBUGX32 next to a
// simulation-only wire and selects a use of that wire with
// `ifdef SIMULBUGX32` -- "Use of undeclared identifier auResult".  The
// synthesizable `else` branch must be taken: y = a.
module fp_macro(input logic [7:0] a, output logic [7:0] y);
// synthesis translate_off
  `define FPMD_SIMUL_ONLY 1
  wire [7:0] sim_only = a + 8'd1;
// synthesis translate_on
`ifdef FPMD_SIMUL_ONLY
  assign y = sim_only;
`else
  assign y = a;
`endif
endmodule
