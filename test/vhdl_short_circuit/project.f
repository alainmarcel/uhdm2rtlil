# Short-circuit `and` / `or` over a boolean generic, and `not` of that
# generic, against GHDL's own synthesis.  Without the fix read_uhdm folds
# the right operand (2**40 iterations: it never finishes) and reads
# `not FAST` as true.
# top: vhdl_short_circuit
# mode: uhdm-only
# ghdl: vhdl_short_circuit dut.vhd -e vhdl_short_circuit
# simref: ghdl_ref.v vhdl_short_circuit
dut.vhd
