create_clock -period 10.0 -name clk [get_ports clk]
create_generated_clock -name gclk -divide_by 1 -source [get_pins u_clk/u_bufg/I] [get_pins u_clk/u_bufg/O]
