# Every clock is declared, and nothing says clk and clk_b are asynchronous:
# for the constraints the path into `u` is a synchronous one.
create_clock -name clk -period 10.0 [get_ports clk]
create_clock -name clk_b -period 12.0 [get_ports clk_b]
set_case_analysis 0 [get_ports test_en]
