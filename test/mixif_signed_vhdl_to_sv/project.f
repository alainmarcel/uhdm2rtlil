# VHDL numeric_std signed -> SV logic signed ports.
# Reference: read_slang of the SystemVerilog side alone (svcore.sv, top smac_sv).
# top: mixif_signed_vhdl_to_sv
# mode: uhdm-only
# (No # simref while this test is in structural_expected_fail.txt: the
# Verilator co-sim diverges exactly where the structural proof fails.)
svcore.sv
svmid.sv
top.vhd
