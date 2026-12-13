# SV parameterized interface + modport -> VHDL entity (generic from $bits of a member, ports from members).
# Reference: GHDL's synthesis of the VHDL core (# ghdl:).
# top: mixif_iface_param_to_generic
# mode: uhdm-only
# ghdl: mixif_iface_param_to_generic -gW=7 vcore.vhd -e add_core
# simref: ghdl_ref.v mixif_iface_param_to_generic
vcore.vhd
top.sv
