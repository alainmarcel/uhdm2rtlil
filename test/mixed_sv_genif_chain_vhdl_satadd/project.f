# SV wrapper: an if/else-if/else generate chain on a width from a constant
# function, around a VHDL saturating adder.
# Reference: GHDL's synthesis of the VHDL core ALONE, renamed to the SV
# top (# ghdl:), proved port to port in test_structural.ys.
# top: mixed_sv_genif_chain_vhdl_satadd
# mode: uhdm-only
# ghdl: mixed_sv_genif_chain_vhdl_satadd -gW=8 vcore.vhd -e sat_core
# simref: ghdl_ref.v mixed_sv_genif_chain_vhdl_satadd
vcore.vhd
top.sv
