# SV logic [7:0] parameter -> VHDL std_logic_vector generic.
# Reference: GHDL's synthesis of the VHDL core alone (# ghdl:).
# top: mixif_generic_slv
# mode: uhdm-only
# ghdl: mixif_generic_slv -gKEY=10100101 vcore.vhd -e key_core
# simref: ghdl_ref.v mixif_generic_slv
vcore.vhd
top.sv
