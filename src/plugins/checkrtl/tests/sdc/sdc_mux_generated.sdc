create_clock -name clk_a -period 10 [get_ports clk_a]
create_clock -name clk_b -period 8 [get_ports clk_b]
create_generated_clock -name cmux -source [get_ports clk_a] [get_pins cmux]
