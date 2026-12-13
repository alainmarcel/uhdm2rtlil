# SV wrapper: an array of four 2-bit VHDL instances whose outputs are
# re-assembled (one of them in reversed slice order) into the 8-bit result.
# Reference: GHDL's synthesis of the VHDL core ALONE, renamed to the SV
# top (# ghdl:), proved port to port in test_structural.ys.
# top: mixed_sv_inst_array_vhdl_nand
# mode: uhdm-only
# ghdl: mixed_sv_inst_array_vhdl_nand -gW=8 vcore.vhd -e bitop_core
vcore.vhd
top.sv
