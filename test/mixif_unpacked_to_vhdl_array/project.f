# SV unpacked logic [7:0] d [4] -> VHDL array (0 to 3) of std_logic_vector.
# Reference: GHDL's synthesis of the VHDL core alone (# ghdl:).
# top: mixif_unpacked_to_vhdl_array
# mode: uhdm-only
# ghdl: mixif_unpacked_to_vhdl_array vcore.vhd -e pick_core
# simref: ghdl_ref.v mixif_unpacked_to_vhdl_array
vcore.vhd
vmid.vhd
top.sv
