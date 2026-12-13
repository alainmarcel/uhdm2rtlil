# SV packed [3:0][7:0] -> VHDL array (3 downto 0) of std_logic_vector.
# Reference: GHDL's synthesis of the VHDL core alone (# ghdl:).
# top: mixif_packed2d_to_vhdl_aoa
# mode: uhdm-only
# ghdl: mixif_packed2d_to_vhdl_aoa vcore.vhd -e pick_core
# simref: ghdl_ref.v mixif_packed2d_to_vhdl_aoa
vcore.vhd
vmid.vhd
top.sv
