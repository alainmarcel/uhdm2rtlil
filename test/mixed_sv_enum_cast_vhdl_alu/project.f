# SV wrapper: the opcode cast to a package enum and back (through a
# conditional that rebuilds it), around a VHDL ALU written with process(all).
# Reference: GHDL's synthesis of the VHDL core ALONE, renamed to the SV
# top (# ghdl:), proved port to port in test_structural.ys.
# top: mixed_sv_enum_cast_vhdl_alu
# mode: uhdm-only
# ghdl: mixed_sv_enum_cast_vhdl_alu vcore.vhd -e alu2_core
# simref: ghdl_ref.v mixed_sv_enum_cast_vhdl_alu
vcore.vhd
top.sv
