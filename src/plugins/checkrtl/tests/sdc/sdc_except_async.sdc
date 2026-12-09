create_clock -name wclk -period 10 [get_ports wclk]
create_clock -name rclk -period 7 [get_ports rclk]
create_clock -name clk_c -period 5 [get_ports clk_c]
set_clock_groups -asynchronous -group {wclk} -group {rclk} -group {clk_c}
