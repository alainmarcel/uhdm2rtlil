# SV defparam through a VHDL level onto a nested SV parameter (top.u_v.u_s.W = 6).
# Oracle: read_slang of svref.sv, the same hierarchy written in SystemVerilog
# alone with every override in place (top ref_top).
# top: mixxref_defparam_sv_under_vhdl
# mode: uhdm-only
# (No # simref while this test is in structural_expected_fail.txt: the
# Verilator co-sim diverges exactly where the structural proof fails.)
leaf.sv
vmid.vhd
top.sv
