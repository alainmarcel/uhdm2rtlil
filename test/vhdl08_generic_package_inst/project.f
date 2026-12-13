# VHDL-2008 generic package and package instantiation: one generic package
# instantiated twice (`package p is new gp generic map (...)`) with different
# widths and offsets.
# Values proved by test_structural.ys come from nvc (tb_nvc.vhd).
# top: vhdl08_generic_package_inst
# mode: uhdm-only
# ghdl: vhdl08_generic_package_inst dut.vhd -e vhdl08_generic_package_inst
dut.vhd
