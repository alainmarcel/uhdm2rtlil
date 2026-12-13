# SV imports a VHDL package (constants).
# Reference: GHDL's synthesis of the VHDL core (# ghdl:).
# top: mixif_vhdl_pkg_in_sv
# mode: uhdm-only
# ghdl: mixif_vhdl_pkg_in_sv vpkg.vhd vcore.vhd -e kadd_core
# simref: ghdl_ref.v mixif_vhdl_pkg_in_sv
vpkg.vhd
vcore.vhd
top.sv
