create_clock -name clk_main -period 10 [get_ports clk_main]
create_clock -name clk_io   -period 10 [get_ports clk_io]
create_clock -name spi_sck  -period 40 [get_ports sck]
set_clock_groups -asynchronous -group {clk_main} -group {clk_io} -group {spi_sck}
set_case_analysis 0 [get_ports scanmode_i]
