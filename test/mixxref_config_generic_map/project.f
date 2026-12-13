# VHDL configuration binding a component to an SV module with a generic map (W => 6).
# Oracle: read_slang of svref.sv, the same hierarchy written in SystemVerilog
# alone with every override in place (top ref_top).
# top: mixxref_config_generic_map
# mode: uhdm-only
# (No # simref while this test is in structural_expected_fail.txt: the
# Verilator co-sim diverges exactly where the structural proof fails.)
leaf.sv
top.vhd
