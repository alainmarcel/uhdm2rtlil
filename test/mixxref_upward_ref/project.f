# Upward hierarchical reference from an SV module instantiated under VHDL to the SV top.
# Oracle: read_slang of svref.sv, the same hierarchy written in SystemVerilog
# alone with every override in place (top ref_top).
# top: mixxref_upward_ref
# mode: uhdm-only
# (No # simref while this test is in structural_expected_fail.txt: the
# Verilator co-sim diverges exactly where the structural proof fails.)
leaf.sv
vmid.vhd
top.sv
