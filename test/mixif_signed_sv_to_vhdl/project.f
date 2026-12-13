# SV logic signed -> VHDL numeric_std signed ports.
# Reference: GHDL's synthesis of the VHDL core (# ghdl:).
# top: mixif_signed_sv_to_vhdl
# mode: uhdm-only
# ghdl: mixif_signed_sv_to_vhdl vcore.vhd -e smac_core
# simref: ghdl_ref.v mixif_signed_sv_to_vhdl
vcore.vhd
vmid.vhd
top.sv
