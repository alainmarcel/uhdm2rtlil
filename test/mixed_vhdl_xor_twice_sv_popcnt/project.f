# VHDL wrapper instantiating the SV popcount core twice; the results are
# XORed together and XORed back.  Reference: read_slang of the core alone.
# top: mixed_vhdl_xor_twice_sv_popcnt
# mode: uhdm-only
# simref: svcore.sv popcnt_core
svcore.sv
top.vhd
