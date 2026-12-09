create_clock -name wclk -period 10 [get_ports wclk]
create_clock -name rclk -period 7 [get_ports rclk]
create_clock -name clk_c -period 5 [get_ports clk_c]
create_clock -name vclk -period 5
set_max_delay -datapath_only 7 -from [get_clocks wclk] -to [get_clocks rclk]
set_max_delay -datapath_only 7 -from [get_clocks rclk] -to [get_clocks wclk]
# nothing goes from wclk to clk_c: matches nothing
set_false_path -from [get_clocks wclk] -to [get_clocks clk_c]
# a virtual clock is for the ports: not reported
set_false_path -from [get_clocks vclk] -to [get_clocks clk_c]
