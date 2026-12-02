# Mission mode of tests/sdc/sdc.sv
create_clock -name clk -period 10.0 [get_ports clk]
create_clock -name scan_clk -period 100.0 [get_ports {scan_clk}]
# clk_b is forgotten; d[0] is no clock; clk_old does not exist
create_clock -name data_clk -period 10.0 [get_ports d[0]]
create_clock -name old -period 10.0 \
    [get_ports clk_old]
create_clock -name virt -period 10.0
set_clock_groups -asynchronous -group {clk} -group {scan_clk}
set_case_analysis 0 [get_ports test_en]
set_input_delay 1.0 -clock clk [get_ports d]
