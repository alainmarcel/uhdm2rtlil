# An `or` of two async resets, and an edge arm whose else only asserts
# (#2027, GHDL issue1978 and issue1273 assert6): both were refused as an
# unsupported clocked-process shape.
# top: vhdl_reset_or_assert_else
# mode: uhdm-only
# simref: ref.v vhdl_reset_or_assert_else
dut.vhd
