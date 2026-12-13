# Undriven ports read their default, unassigned signals their initial value
# (#2041), proved against GHDL.
# top: vhdl_net_initial_value
# mode: uhdm-only
# ghdl: vhdl_net_initial_value dut.vhd -e vhdl_net_initial_value
# No simref: GHDL's synthesis drives the undriven `out` port q1 with 'Z'
# where `ghdl -r` gives its default "101" (test_structural.ys proves q1).
dut.vhd
