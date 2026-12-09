create_clock -name wclk -period 10 [get_ports wclk]
create_clock -name rclk -period 7 [get_ports rclk]
create_clock -name clk_c -period 5 [get_ports clk_c]
set_max_delay -datapath_only 7 -from [get_clocks wclk] -to [get_clocks rclk]
set_max_delay -datapath_only 7 -from [get_clocks rclk] -to [get_clocks wclk]
# wrong: the two clocks run at the same time, each on its own port
set_clock_groups -physically_exclusive -group {wclk} -group {rclk}
set_clock_groups -asynchronous -group {clk_c}
