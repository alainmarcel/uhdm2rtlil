# SV nested packed struct -> VHDL nested record port.
# Reference: GHDL's synthesis of the VHDL core alone (# ghdl:).
# top: mixif_nested_struct_record
# mode: uhdm-only
# ghdl: mixif_nested_struct_record vcore.vhd -e alu_core
# simref: ghdl_ref.v mixif_nested_struct_record
vcore.vhd
vmid.vhd
top.sv
