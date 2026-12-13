# SV leaves a VHDL input with a default value (and an output) unconnected.
# Reference: GHDL's synthesis of the VHDL core (# ghdl:).
# top: mixif_open_port_default
# mode: uhdm-only
# ghdl: mixif_open_port_default vcore.vhd -e acc_core
# (No # simref while this test is in structural_expected_fail.txt: the
# Verilator co-sim diverges exactly where the structural proof fails.)
vcore.vhd
vmid.vhd
top.sv
