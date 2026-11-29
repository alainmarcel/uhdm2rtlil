// BaseJump STL's bsg_defines.sv idiom: under SYNTHESIS, a tool it does not
// recognise gets a deliberate syntax error.  Without `YOSYS` read_sv failed on
// it (seven BlackParrot sv-tests rows).
`ifdef SYNTHESIS
  `ifdef YOSYS
  `define BSG_VIVADO_SYNTH_FAILS
  `else
  `define BSG_VIVADO_SYNTH_FAILS this_module_is_not_synthesizeable_in_vivado
  `endif
`endif

module yosys_macro(output logic [1:0] y);
`BSG_VIVADO_SYNTH_FAILS
`ifdef YOSYS
  assign y = 2'd2;
`else
  assign y = 2'd1;
`endif
endmodule
