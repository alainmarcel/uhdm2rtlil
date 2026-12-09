create_clock -name wclk -period 10 [get_ports wclk]
create_clock -name rclk -period 7 [get_ports rclk]
create_clock -name clk_c -period 5 [get_ports clk_c]
set_clock_groups -asynchronous -group {wclk} -group {rclk} -group {clk_c}
# write pointer into rclk: bounded between the clocks
set_max_delay -datapath_only 7 -from [get_clocks wclk] -to [get_clocks rclk]
# read pointer into wclk: bounded on its registers
set_bus_skew -from [get_cells u_fifo/rgray_reg*] -to [get_cells u_fifo/rgray_w1_reg*] 5
