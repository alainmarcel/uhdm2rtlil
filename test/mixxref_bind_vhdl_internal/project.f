# SV bind onto a VHDL entity, the checker reading the entity's internal signal.
# Oracle: GHDL's synthesis of the VHDL leaf (# ghdl:); the bound $check is counted.
# top: mixxref_bind_vhdl_internal
# mode: uhdm-only
# ghdl: mixxref_bind_vhdl_internal vleaf.vhd -e vleaf
# simref: ghdl_ref.v mixxref_bind_vhdl_internal
vleaf.vhd
top.sv
