# VHDL wrapper whose VHDL-2008 case-generate (alternative picked by a
# generic set from the top) reverses the operands and reverses them back,
# around an SV min/max core.  Reference: read_slang of the core alone.
# top: mixed_vhdl_case_gen_sv_minmax
# mode: uhdm-only
# simref: svcore.sv minmax_core
svcore.sv
top.vhd
