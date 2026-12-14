# Several edge ifs on one clock in one process (#2027), proved against the
# semantics of GHDL's simulator (its synthesis drops `got <= '0'`).
# top: vhdl_multi_edge_same_clock
# mode: uhdm-only
# simref: ref.v vhdl_multi_edge_same_clock
dut.vhd
