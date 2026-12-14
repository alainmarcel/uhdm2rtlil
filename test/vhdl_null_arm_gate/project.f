# A `null` arm gating an async-reset clocked process (#2027, GHDL dff08 and
# issue964): the process was refused as an unsupported clocked shape.
# top: vhdl_null_arm_gate
# mode: uhdm-only
# ghdl: vhdl_null_arm_gate dut.vhd -e vhdl_null_arm_gate
# simref: ghdl_ref.v vhdl_null_arm_gate
dut.vhd
