# SV packed struct -> VHDL record port (field by field).
# Reference: GHDL's synthesis of the VHDL core alone (# ghdl:).
# top: mixif_struct_to_record
# mode: uhdm-only
# ghdl: mixif_struct_to_record vcore.vhd -e alu_core
# simref: ghdl_ref.v mixif_struct_to_record
vcore.vhd
vmid.vhd
top.sv
