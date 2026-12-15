# The edge test inside a function, settled to TRUE by a generic (#2027,
# GhdlGna issue317 `registered(Clock, ADD_INPUT_REGISTERS)`): a wire, not a
# flop.  GHDL 4.1's synthesis crashes on it (CONSTRAINT_ERROR in
# synth-vhdl_context) and later versions write an always-open latch, so
# there is no GHDL reference; test_structural.ys proves the value.
# top: vhdl_edge_fn_unregistered
# mode: uhdm-only
dut.vhd
