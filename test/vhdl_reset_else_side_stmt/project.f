# Statements beside the edge `if` in an async reset's else (#2027, GHDL
# issue2273 mc8051): combinational outputs plus an async-reset flop.
# top: vhdl_reset_else_side_stmt
# mode: uhdm-only
# ghdl: vhdl_reset_else_side_stmt dut.vhd -e vhdl_reset_else_side_stmt
# simref: ghdl_ref.v vhdl_reset_else_side_stmt
dut.vhd
