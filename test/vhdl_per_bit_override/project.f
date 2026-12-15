# VHDL clocked processes with a per-bit override after the edge `if` (GHDL
# issue2746, #2027): a conditional override of a bit and a slice, an
# unconditional one, two overlapping overrides under different controls,
# and a whole-signal override.  GHDL's synthesis of the overlap is wrong, so
# the reference is ref.vhd, which tb_ref.vhd checks against dut.vhd under
# GHDL's simulator.
# top: vhdl_per_bit_override
# mode: uhdm-only
# ghdl: vhdl_per_bit_override dut.vhd ref.vhd -e vhdl_per_bit_override_ref
# simref: ghdl_ref.v vhdl_per_bit_override
dut.vhd
