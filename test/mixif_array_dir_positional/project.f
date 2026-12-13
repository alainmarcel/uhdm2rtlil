# SV unpacked [3:0] (descending) -> VHDL array (0 to 3): positional association.
# Reference: GHDL's synthesis of the VHDL core alone (# ghdl:).
# top: mixif_array_dir_positional
# mode: uhdm-only
# ghdl: mixif_array_dir_positional vcore.vhd -e pick_core
# (No # simref while this test is in structural_expected_fail.txt: the
# Verilator co-sim diverges exactly where the structural proof fails.)
vcore.vhd
vmid.vhd
top.sv
