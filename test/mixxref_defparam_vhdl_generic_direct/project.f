# SV defparam directly onto a VHDL entity's generic (u_k.K = 5).
# Oracle: GHDL's synthesis of the VHDL entity with K = 5 (the override in place).
# top: mixxref_defparam_vhdl_generic_direct
# mode: uhdm-only
# ghdl: mixxref_defparam_vhdl_generic_direct -gK=5 vleaf.vhd -e kmul
# (No # simref while this test is in structural_expected_fail.txt: the
# Verilator co-sim diverges exactly where the structural proof fails.)
vleaf.vhd
top.sv
