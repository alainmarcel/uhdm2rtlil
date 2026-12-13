# SV vectors -> VHDL ranged integer (natural range 0 to 255) ports.
# Reference: GHDL's synthesis of the VHDL core (# ghdl:).
# top: mixif_natural_range_port
# mode: uhdm-only
# ghdl: mixif_natural_range_port vcore.vhd -e badd_core
# simref: ghdl_ref.v mixif_natural_range_port
vcore.vhd
vmid.vhd
top.sv
