# A defparam through VHDL reaching one of two instances of the same SV module.
# Oracle: read_slang of svref.sv, the same hierarchy written in SystemVerilog
# alone with every override in place (top ref_top).
# top: mixxref_defparam_two_depths
# mode: uhdm-only
# (No # simref while this test is in structural_expected_fail.txt: the
# Verilator co-sim diverges exactly where the structural proof fails.)
leaf.sv
vmid.vhd
top.sv
