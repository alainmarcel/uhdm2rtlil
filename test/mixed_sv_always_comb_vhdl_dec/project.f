# SV wrapper: always_comb for loops copying the inputs bit by bit and a
# case that maps every reachable one-hot value to itself, around a VHDL
# decoder / priority encoder.
# Reference: GHDL's synthesis of the VHDL core ALONE, renamed to the SV
# top (# ghdl:), proved port to port in test_structural.ys.
# top: mixed_sv_always_comb_vhdl_dec
# mode: uhdm-only
# ghdl: mixed_sv_always_comb_vhdl_dec vcore.vhd -e dec_core
# simref: ghdl_ref.v mixed_sv_always_comb_vhdl_dec
vcore.vhd
top.sv
