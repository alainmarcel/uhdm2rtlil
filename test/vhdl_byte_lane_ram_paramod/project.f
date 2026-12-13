# A byte-lane RAM at its default generics and in a paramod copy, against
# GHDL's synthesis (bounded SAT miter from the zero init both sides share).
# top: vhdl_byte_lane_ram_paramod
# mode: uhdm-only
# ghdl: vhdl_byte_lane_ram_paramod dut.vhd -e vhdl_byte_lane_ram_paramod
# simref: ghdl_ref.v vhdl_byte_lane_ram_paramod
dut.vhd
