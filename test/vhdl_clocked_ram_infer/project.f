# A RAM written by a VHDL clocked process is one $mem, against GHDL's own
# synthesis (bounded SAT miter from the zero init both sides share).
# top: vhdl_clocked_ram_infer
# mode: uhdm-only
# ghdl: vhdl_clocked_ram_infer dut.vhd -e vhdl_clocked_ram_infer
# simref: ghdl_ref.v vhdl_clocked_ram_infer
dut.vhd
