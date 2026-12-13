# SV wrapper: the VHDL multiplier instantiated three times (named,
# swapped, positional) and the products XORed back into one.
# Reference: GHDL's synthesis of the VHDL core ALONE, renamed to the SV
# top (# ghdl:), proved port to port in test_structural.ys.
# top: mixed_sv_xor3_vhdl_mul
# mode: uhdm-only
# ghdl: mixed_sv_xor3_vhdl_mul -gW=4 vcore.vhd -e mul_core
vcore.vhd
top.sv
