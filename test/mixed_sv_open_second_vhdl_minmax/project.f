# SV wrapper: the VHDL min/max core twice, positional and named, with
# an unused (open) output on each.
# Reference: GHDL's synthesis of the VHDL core ALONE, renamed to the SV
# top (# ghdl:), proved port to port in test_structural.ys.
# top: mixed_sv_open_second_vhdl_minmax
# mode: uhdm-only
# ghdl: mixed_sv_open_second_vhdl_minmax vcore.vhd -e minmax_core
# simref: ghdl_ref.v mixed_sv_open_second_vhdl_minmax
vcore.vhd
top.sv
