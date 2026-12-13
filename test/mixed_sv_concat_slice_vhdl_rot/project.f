# SV wrapper: nibble split and re-concatenation in the port map, the
# result re-assembled through +: / -: part-selects, around a VHDL rotator.
# Reference: GHDL's synthesis of the VHDL core ALONE, renamed to the SV
# top (# ghdl:), proved port to port in test_structural.ys.
# top: mixed_sv_concat_slice_vhdl_rot
# mode: uhdm-only
# ghdl: mixed_sv_concat_slice_vhdl_rot vcore.vhd -e rot_core
# simref: ghdl_ref.v mixed_sv_concat_slice_vhdl_rot
vcore.vhd
top.sv
