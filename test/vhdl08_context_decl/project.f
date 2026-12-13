# VHDL-2008 context declaration: the library and use clauses come from
# `context work.arith_ctx;` (a context may not name WORK, so the user
# package is used separately).
# Values proved by test_structural.ys come from nvc (tb_nvc.vhd).
# top: vhdl08_context_decl
# mode: uhdm-only
# ghdl: vhdl08_context_decl dut.vhd -e vhdl08_context_decl
dut.vhd
