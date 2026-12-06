create_clock -period 10.0 -name clk_a [get_ports clk_a]
create_clock -period 8.0 -name clk_b [get_ports clk_b]
set_false_path -to [get_pins sync_reg_reg[0]/D]
