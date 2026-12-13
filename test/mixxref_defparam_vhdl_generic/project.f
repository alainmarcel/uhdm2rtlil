# SV defparam onto a VHDL entity's generic, through an SV level (u_m.u_k.K = 5).
# Oracle: GHDL's synthesis of the VHDL entity with K = 5 (the override in place).
# top: mixxref_defparam_vhdl_generic
# mode: uhdm-only
# ghdl: mixxref_defparam_vhdl_generic -gK=5 vleaf.vhd -e kmul
# (No # simref while this test is in structural_expected_fail.txt: the
# Verilator co-sim diverges exactly where the structural proof fails.)
vleaf.vhd
top.sv
