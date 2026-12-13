# SV wrapper: unpacked-array unpack, rotate, rotate back and repack,
# around a VHDL adder tree over the fields of a vector.
# Reference: GHDL's synthesis of the VHDL core ALONE, renamed to the SV
# top (# ghdl:), proved port to port in test_structural.ys.
# top: mixed_sv_unpacked_vhdl_sum4
# mode: uhdm-only
# ghdl: mixed_sv_unpacked_vhdl_sum4 vcore.vhd -e sum4_core
# simref: ghdl_ref.v mixed_sv_unpacked_vhdl_sum4
vcore.vhd
top.sv
