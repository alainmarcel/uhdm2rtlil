# SV packed [0:3][7:0] -> VHDL 2-D array (0 to 3, 7 downto 0) of std_logic.
# Reference: GHDL's synthesis of the VHDL core alone (# ghdl:).
# top: mixif_vhdl_2d_array
# mode: uhdm-only
# ghdl: mixif_vhdl_2d_array vcore.vhd -e pick_core
# (No # simref while this test is in structural_expected_fail.txt: the
# Verilator co-sim diverges exactly where the structural proof fails.)
vcore.vhd
vmid.vhd
top.sv
