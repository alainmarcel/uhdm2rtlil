# VHDL individual (sliced) association of SV vector ports.
# Reference: read_slang of the SystemVerilog side alone (svcore.sv, top mul_sv).
# top: mixif_partial_assoc_to_sv
# mode: uhdm-only
# (No # simref while this test is in structural_expected_fail.txt: the
# Verilator co-sim diverges exactly where the structural proof fails.)
svcore.sv
top.vhd
