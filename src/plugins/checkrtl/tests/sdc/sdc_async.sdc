# clk and clk_b are declared asynchronous: `u` is a crossing for rule cdc.
# Four things here do not match the design.
create_clock -name clk -period 10.0 [get_ports clk]
create_clock -name clk_b -period 12.0 [get_ports clk_b]
# 1. a second clock on the same port, declared asynchronous to the first
create_clock -name clk_alias -period 10.0 -add [get_ports clk]
# 2. div is divided from clk_b, not from clk
create_generated_clock -name div_clk -source [get_ports clk] -divide_by 2 [get_nets div]
# 3. `ghost` is no clock of this file
set_clock_groups -asynchronous -group {clk div_clk} -group {clk_b} -group {clk_alias ghost}
# 4. there is no such port
set_case_analysis 0 [get_ports scan_en]
set_case_analysis 0 [get_ports test_en]
