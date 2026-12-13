# A shared-variable true dual-port RAM (two clock domains) is one $mem
# with two write ports, proved against GHDL's synthesis (#2036).
# top: vhdl_shared_var_dpram
# mode: uhdm-only
# ghdl: vhdl_shared_var_dpram --std=93c -frelaxed -fsynopsys dut.vhd -e vhdl_shared_var_dpram
# simref: ghdl_ref.v vhdl_shared_var_dpram
dut.vhd
