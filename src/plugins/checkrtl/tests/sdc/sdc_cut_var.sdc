create_clock -period 10.0 -name clk_a [get_ports clk_a]
create_clock -period 8.0 -name clk_b [get_ports clk_b]
set a [get_clocks clk_a]
set_false_path -from $a -to [get_clocks clk_b]
set_false_path -from [get_clocks clk_b] -to $a
