create_clock -period 10.0 -name clk_a [get_ports clk_a]
create_clock -period 8.0 -name clk_b [get_ports clk_b]
set_max_delay -datapath_only 8.0 -from [get_clocks clk_a] -to [get_clocks ghost]
