# SV declares a signal of a VHDL record type (imported VHDL package).
# Reference: GHDL's synthesis of the VHDL core (# ghdl:).
# top: mixif_vhdl_record_type_in_sv
# mode: uhdm-only
# ghdl: mixif_vhdl_record_type_in_sv vcore.vhd -e alu_core
# (No # simref while this test is in structural_expected_fail.txt: the
# Verilator co-sim diverges exactly where the structural proof fails.)
vcore.vhd
vmid.vhd
top.sv
