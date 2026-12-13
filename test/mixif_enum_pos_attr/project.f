# SV enum -> VHDL enumeration port, converted on the VHDL side with 'pos.
# Reference: GHDL's synthesis of the VHDL core alone (# ghdl:).
# top: mixif_enum_pos_attr
# mode: uhdm-only
# ghdl: mixif_enum_pos_attr vcore.vhd -e alu_core
# (No # simref while this test is in structural_expected_fail.txt: the
# Verilator co-sim diverges exactly where the structural proof fails.)
vcore.vhd
vmid.vhd
top.sv
