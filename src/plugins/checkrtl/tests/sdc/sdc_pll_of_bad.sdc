create_clock -period 10.0 -name clk [get_ports clk]
create_clock -period 8.0 -name clk_b [get_ports clk_b]
set_clock_groups -asynchronous -group [get_clocks -of_objects [get_pins u_pll/RST]] -group [get_clocks clk_b]
set_clock_groups -asynchronous -group [get_clocks -of_objects [get_pins u_none/O]] -group [get_clocks clk_b]
