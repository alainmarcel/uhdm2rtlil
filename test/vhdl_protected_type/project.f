# A protected-type variable's methods keep state (#2044).  GHDL cannot
# synthesize a protected type: the reference is ref.vhd, the same logic with
# a plain variable, which tb.vhd shows agrees with dut.vhd under ghdl -r.
# top: vhdl_protected_type
# mode: uhdm-only
# ghdl: vhdl_protected_type ref.vhd -e vhdl_protected_type_ref
# simref: ghdl_ref.v vhdl_protected_type
dut.vhd
