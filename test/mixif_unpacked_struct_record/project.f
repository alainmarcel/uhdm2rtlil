# SV UNPACKED struct -> VHDL record port.
# Reference: GHDL's synthesis of the VHDL core alone (# ghdl:).
# top: mixif_unpacked_struct_record
# mode: uhdm-only
# ghdl: mixif_unpacked_struct_record vcore.vhd -e alu_core
# simref: ghdl_ref.v mixif_unpacked_struct_record
vcore.vhd
vmid.vhd
top.sv
