# VHDL-2008 external name crossing an SV level into a VHDL leaf's internal signal.
# Oracle: GHDL's synthesis of the leaf with that signal brought out (vref.vhd).
# top: mixxref_vhdl_external_name_deep
# mode: uhdm-only
# ghdl: mixxref_vhdl_external_name_deep vleaf.vhd vref.vhd -e xref
# simref: ghdl_ref.v mixxref_vhdl_external_name_deep
vleaf.vhd
smid.sv
top.vhd
