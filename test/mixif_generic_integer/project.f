# SV int parameter -> VHDL integer generic (sizes the ports).
# Reference: GHDL's synthesis of the VHDL core alone (# ghdl:).
# top: mixif_generic_integer
# mode: uhdm-only
# ghdl: mixif_generic_integer -gW=6 vcore.vhd -e add_core
# simref: ghdl_ref.v mixif_generic_integer
vcore.vhd
top.sv
