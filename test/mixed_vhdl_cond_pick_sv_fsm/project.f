# VHDL wrapper running two instances of a clocked SV FSM (one positional,
# one named) and picking either output with a conditional assignment on an
# input.  Reference: read_slang of the core alone, from the zero state.
# top: mixed_vhdl_cond_pick_sv_fsm
# mode: uhdm-only
# simref: svcore.sv seq_core
svcore.sv
top.vhd
