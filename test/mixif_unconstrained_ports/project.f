# SV vectors -> UNCONSTRAINED VHDL ports, one entity bound at two widths.
# Reference: GHDL's synthesis of the VHDL core (# ghdl:).
# top: mixif_unconstrained_ports
# mode: uhdm-only
# ghdl: mixif_unconstrained_ports vcore.vhd vref.vhd -e uref
# (No # simref while this test is in structural_expected_fail.txt: the
# Verilator co-sim diverges exactly where the structural proof fails.)
vcore.vhd
vmid.vhd
top.sv
