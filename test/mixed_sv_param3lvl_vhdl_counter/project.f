# SV wrapper: the width parameter passed down three levels (defaults
# overridden and restored, .* and .name implicit connections) to a VHDL
# up/down counter.
# Reference: GHDL's synthesis of the VHDL core ALONE, renamed to the SV
# top (# ghdl:), proved port to port in test_structural.ys.
# top: mixed_sv_param3lvl_vhdl_counter
# mode: uhdm-only
# ghdl: mixed_sv_param3lvl_vhdl_counter -gW=7 vcore.vhd -e cnt_core
# simref: ghdl_ref.v mixed_sv_param3lvl_vhdl_counter
vcore.vhd
top.sv
