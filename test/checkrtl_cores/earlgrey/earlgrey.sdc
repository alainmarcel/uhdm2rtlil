# OpenTitan Earlgrey (top_earlgrey), mission mode.
# Primary clocks (AST outputs) and external interface clocks.
create_clock -name clk_main -period 10.0   [get_ports clk_main_i]
create_clock -name clk_io   -period 10.4   [get_ports clk_io_i]
create_clock -name clk_usb  -period 20.8   [get_ports clk_usb_i]
create_clock -name clk_aon  -period 5000.0 [get_ports clk_aon_i]
create_clock -name jtag_tck -period 100.0  [get_ports jtag_tck_i]
create_clock -name spi_sck  -period 40.0   [get_ports dio_in_i[14]]
# Clocks divided from clk_io in clkmgr.
create_generated_clock -name clk_io_div2 -source [get_ports clk_io_i] -divide_by 2 [get_pins u_clkmgr/clk_io_div2_i]
create_generated_clock -name clk_io_div4 -source [get_ports clk_io_i] -divide_by 4 [get_pins u_clkmgr/clk_io_div4_i]
# The clock sources are asynchronous to each other; the divided clocks are
# synchronous to clk_io.
set_clock_groups -asynchronous \
    -group {clk_main} \
    -group {clk_io clk_io_div2 clk_io_div4} \
    -group {clk_usb} \
    -group {clk_aon} \
    -group {jtag_tck} \
    -group {spi_sck}
# Mission mode: no scan.
set_case_analysis 0 [get_ports scanmode_i]
set_case_analysis 1 [get_ports scan_rst_ni]
