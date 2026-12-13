# VHDL wrapper XORing every bus with a package constant (and its
# complement) twice, once in the port map, around an SV mask core.
# Reference: read_slang of the core alone.
# top: mixed_vhdl_const_tieoff_sv_and
# mode: uhdm-only
# simref: svcore.sv mask_core
svcore.sv
pkg.vhd
top.vhd
