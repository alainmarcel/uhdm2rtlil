create_clock -period 8.0 -name clk_a [get_ports clk_a]
create_clock -period 40.0 -name clk_b [get_ports clk_b]
set_clock_groups -asynchronous -group [get_clocks clk_a] -group [get_clocks clk_b]
set_false_path -to [get_pins -filter {REF_PIN_NAME =~ Z*} -of_objects [get_cells u_mux]]
