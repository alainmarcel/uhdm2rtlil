# VHDL array (0 to 3) of std_logic_vector -> SV unpacked logic [7:0] d [4].
# Reference: read_slang of the SV core alone.
# top: mixif_vhdl_aoa_to_sv_unpacked
# mode: uhdm-only
# (No # simref while this test is in structural_expected_fail.txt: the
# Verilator co-sim diverges exactly where the structural proof fails.)
svcore.sv
svmid.sv
top.vhd
