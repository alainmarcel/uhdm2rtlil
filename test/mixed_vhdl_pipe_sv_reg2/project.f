# VHDL wrapper (ascending-range copies that reverse the index order twice,
# an output concatenation of halves) around a pipelined SV MAC with sync
# reset.  Reference: read_slang of the core alone, from the zero state.
# top: mixed_vhdl_pipe_sv_reg2
# mode: uhdm-only
# simref: svcore.sv mac2_core
svcore.sv
top.vhd
