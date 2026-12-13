# SV string parameter -> VHDL string generic.
# Reference: GHDL's synthesis of the VHDL core alone (# ghdl:).
# top: mixif_generic_string
# mode: uhdm-only
# ghdl: mixif_generic_string -gMODE=SUB vcore.vhd -e str_core
# simref: ghdl_ref.v mixif_generic_string
vcore.vhd
top.sv
