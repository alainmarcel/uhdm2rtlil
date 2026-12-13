# SV hierarchical reference into a VHDL instance's internal signal.
# Reference: GHDL's synthesis of the VHDL side (# ghdl:).
# top: mixif_hier_ref_sv_into_vhdl
# mode: uhdm-only
# ghdl: mixif_hier_ref_sv_into_vhdl vcore.vhd vref.vhd -e href
# simref: ghdl_ref.v mixif_hier_ref_sv_into_vhdl
vcore.vhd
top.sv
