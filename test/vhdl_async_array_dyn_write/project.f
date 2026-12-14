# Dynamic writes into elements of a VHDL array signal with an async reset
# (#2027, GHDL issue2273 mc8051).  Reference: ref.v, the same design in
# SystemVerilog, checked against ghdl -r by simulation.
# top: vhdl_async_array_dyn_write
# mode: uhdm-only
# simref: ref.v vhdl_async_array_dyn_write
dut.vhd
