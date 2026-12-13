# SV real parameter -> VHDL real generic.
# Reference: GHDL's synthesis of the VHDL core (# ghdl:).
# top: mixif_generic_real
# mode: uhdm-only
# ghdl: mixif_generic_real vcore.vhd vref.vhd -e gain_ref
# simref: ghdl_ref.v mixif_generic_real
vcore.vhd
top.sv
