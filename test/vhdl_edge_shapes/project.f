# VHDL clocked-process shapes (#2027): concurrent `when rising_edge`
# statements after the edge `if`, async set + reset arms, an else that
# holds, temporaries before the edge, `when <edge> else q` (two edges of
# one clock: test/vhdl_dual_edge).
# top: vhdl_edge_shapes
# mode: uhdm-only
# ghdl: vhdl_edge_shapes dut.vhd -e vhdl_edge_shapes
# simref: ghdl_ref.v vhdl_edge_shapes
dut.vhd
