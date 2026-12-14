# `clk'event and clk = '1'` as the edge of a VHDL clocked process (#2027,
# GHDL issue2273 mc8051): read as combinational logic before.
# top: vhdl_event_attr_edge
# mode: uhdm-only
# ghdl: vhdl_event_attr_edge dut.vhd -e vhdl_event_attr_edge
# simref: ghdl_ref.v vhdl_event_attr_edge
dut.vhd
