# SV positional parameter and port association -> VHDL entity.
# Reference: GHDL's synthesis of the VHDL core (# ghdl:).
# top: mixif_positional_sv_to_vhdl
# mode: uhdm-only
# ghdl: mixif_positional_sv_to_vhdl -gW=10 vcore.vhd -e add_core
# (No # simref while this test is in structural_expected_fail.txt: the
# Verilator co-sim diverges exactly where the structural proof fails.)
vcore.vhd
top.sv
