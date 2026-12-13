# VHDL wrapper swapping operand halves with concatenations in two port
# maps (VHDL-2008 expression actuals) and swapping the results back,
# around an SV byte-saturating adder.  Reference: read_slang of the core alone.
# top: mixed_vhdl_concat_portmap_sv_swap
# mode: uhdm-only
# simref: svcore.sv bsat_core
svcore.sv
top.vhd
