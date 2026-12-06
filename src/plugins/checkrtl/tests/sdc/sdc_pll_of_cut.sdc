create_clock -period 10.0 -name clk [get_ports clk]
create_clock -period 8.0 -name clk_b [get_ports clk_b]
set pll [get_clocks -of_objects [get_pins u_pll/CLKOUT0]]
set_false_path -from $pll -to [get_clocks -of_objects [get_ports clk_b]]
