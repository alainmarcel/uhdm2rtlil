# SV generate loop around VHDL instances (generic from the genvar).
# Reference: GHDL's synthesis of the VHDL side (# ghdl:).
# top: mixif_sv_gen_vhdl_inst
# mode: uhdm-only
# ghdl: mixif_sv_gen_vhdl_inst vcore.vhd vref.vhd -e lanes_ref
# simref: ghdl_ref.v mixif_sv_gen_vhdl_inst
vcore.vhd
top.sv
