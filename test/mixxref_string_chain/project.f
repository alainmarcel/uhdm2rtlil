# A string parameter relayed SV -> VHDL string generic -> SV string parameter.
# Oracle: read_slang of svref.sv, the same hierarchy written in SystemVerilog
# alone with every override in place (top ref_top).
# top: mixxref_string_chain
# mode: uhdm-only
# (No # simref while this test is in structural_expected_fail.txt: the
# Verilator co-sim diverges exactly where the structural proof fails.)
leaf.sv
vmid.vhd
top.sv
