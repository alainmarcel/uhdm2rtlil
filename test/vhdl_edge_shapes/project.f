# VHDL clocked-process shapes (#2027): concurrent `when rising_edge`
# statements after the edge `if`, and async set + reset arms.
# top: vhdl_edge_shapes
# mode: uhdm-only
# ghdl: vhdl_edge_shapes dut.vhd -e vhdl_edge_shapes
# simref: ghdl_ref.v vhdl_edge_shapes
dut.vhd
