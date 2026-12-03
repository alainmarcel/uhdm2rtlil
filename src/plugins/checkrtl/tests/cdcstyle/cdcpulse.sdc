create_clock -name clk_fast -period 2.0 [get_ports clk_fast]
create_clock -name clk_slow -period 10.0 [get_ports clk_slow]
create_clock -name clk_mid -period 7.0 [get_ports clk_mid]
set_clock_groups -asynchronous -group {clk_fast} -group {clk_slow} -group {clk_mid}
