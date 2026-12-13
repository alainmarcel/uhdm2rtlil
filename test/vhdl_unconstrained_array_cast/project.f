# A conversion to an unconstrained user array type keeps the operand's
# width (#2031), proved against GHDL.
# top: vhdl_unconstrained_array_cast
# mode: uhdm-only
# ghdl: vhdl_unconstrained_array_cast dut.vhd -e vhdl_unconstrained_array_cast
# simref: ghdl_ref.v vhdl_unconstrained_array_cast
dut.vhd
