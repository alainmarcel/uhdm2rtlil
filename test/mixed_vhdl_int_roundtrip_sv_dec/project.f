# VHDL wrapper carrying sel and the encoded output on INTEGER ports of an
# intermediate entity (to_integer / to_unsigned round trips in both port
# maps) around an SV decoder.  Reference: read_slang of the core alone.
# top: mixed_vhdl_int_roundtrip_sv_dec
# mode: uhdm-only
# simref: svcore.sv dec_core
svcore.sv
top.vhd
