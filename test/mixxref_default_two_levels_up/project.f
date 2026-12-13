# Four levels SV -> VHDL -> SV -> VHDL; the top overrides level 2's generic,
# which sets level 3's parameter, which sets level 4's generic (K = 2*(6+1) = 14).
# Oracle: GHDL's synthesis of level 4 with K = 14 (the overrides in place).
# top: mixxref_default_two_levels_up
# mode: uhdm-only
# ghdl: mixxref_default_two_levels_up -gK=14 vleaf.vhd -e kadd
# simref: ghdl_ref.v mixxref_default_two_levels_up
vleaf.vhd
svmid.sv
vmid.vhd
top.sv
