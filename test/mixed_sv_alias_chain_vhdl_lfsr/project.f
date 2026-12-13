# SV wrapper: assignment chains, pass-through submodules and a 2-bit-slice
# generate copy around a VHDL LFSR.
# Reference: GHDL's synthesis of the VHDL core ALONE, renamed to the SV
# top (# ghdl:), proved port to port in test_structural.ys.
# top: mixed_sv_alias_chain_vhdl_lfsr
# mode: uhdm-only
# ghdl: mixed_sv_alias_chain_vhdl_lfsr vcore.vhd -e lfsr_core
# simref: ghdl_ref.v mixed_sv_alias_chain_vhdl_lfsr
vcore.vhd
top.sv
