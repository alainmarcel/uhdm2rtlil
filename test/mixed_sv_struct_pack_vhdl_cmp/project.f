# SV wrapper: operands packed into a struct and a flat vector, cast back,
# and the VHDL comparator's flags returned through a packed struct.
# Reference: GHDL's synthesis of the VHDL core ALONE, renamed to the SV
# top (# ghdl:), proved port to port in test_structural.ys.
# top: mixed_sv_struct_pack_vhdl_cmp
# mode: uhdm-only
# ghdl: mixed_sv_struct_pack_vhdl_cmp vcore.vhd -e cmp_core
# simref: ghdl_ref.v mixed_sv_struct_pack_vhdl_cmp
vcore.vhd
top.sv
