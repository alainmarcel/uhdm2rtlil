create_clock -period 10.0 -name clk_a [get_ports clk_a]
create_clock -period 8.0 -name clk_b [get_ports clk_b]
set_false_path -to [get_pins -filter {REF_PIN_NAME == D} -of_objects [get_cells -hier -filter {NAME =~ *sync_reg_reg[0]}]]
