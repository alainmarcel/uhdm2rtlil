# No override from SV: the VHDL generic default applies.
# Reference: GHDL's synthesis of the VHDL core (# ghdl:).
# top: mixif_generic_default
# mode: uhdm-only
# ghdl: mixif_generic_default vcore.vhd -e add_core
# simref: ghdl_ref.v mixif_generic_default
vcore.vhd
top.sv
