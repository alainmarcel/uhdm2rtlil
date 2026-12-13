# SV time literal -> VHDL time generic.
# Reference: GHDL's synthesis of the VHDL core (# ghdl:).
# top: mixif_generic_time
# mode: uhdm-only
# ghdl: mixif_generic_time vcore.vhd vref.vhd -e tick_ref
# simref: ghdl_ref.v mixif_generic_time
vcore.vhd
top.sv
