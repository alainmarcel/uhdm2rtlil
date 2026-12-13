# The init value of an unpacked-array output port of the top module.
# read_verilog cannot parse unpacked ports, so this is uhdm-only:
# test_structural.ys (no conflicting init / driver, value '{4,5,6}) and the
# read_slang miter from the initial state (test_slang_equiv.ys) are the gates.
# top: unpacked_port_init
# mode: uhdm-only

dut.sv
