# SV wrapper: a packed-struct write request (assignment pattern) and an
# unpacked array of read structs carried through a submodule, around a VHDL
# register file.
# Reference: GHDL's synthesis of the VHDL core ALONE, renamed to the SV
# top (# ghdl:), proved port to port in test_structural.ys.
# top: mixed_sv_struct_wr_vhdl_regfile
# mode: uhdm-only
# ghdl: mixed_sv_struct_wr_vhdl_regfile vcore.vhd -e rf_core
# simref: ghdl_ref.v mixed_sv_struct_wr_vhdl_regfile
vcore.vhd
top.sv
