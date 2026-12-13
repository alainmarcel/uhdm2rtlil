# SV bit / comparison parameters -> VHDL boolean generics.
# Reference: GHDL's synthesis of the VHDL core alone (# ghdl:).
# top: mixif_generic_boolean
# mode: uhdm-only
# ghdl: mixif_generic_boolean -gSUB=true -gREG=true vcore.vhd -e as_core
# simref: ghdl_ref.v mixif_generic_boolean
vcore.vhd
top.sv
