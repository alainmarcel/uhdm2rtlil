# VHDL clocked processes lowered by cofactoring on the edge (#2027): an
# async override after the edge `if`, the edge nested under a level test,
# a combinational output beside the flop, a generic reset level with the
# reset in a procedure, clocked variables read after the `if`, and two
# flops of one edge with different controls, and the edge test inside a
# function (a flop or a wire, by a generic).
# top: vhdl_edge_cofactor
# mode: uhdm-only
# ghdl: vhdl_edge_cofactor --latches dut.vhd -e vhdl_edge_cofactor
# simref: ghdl_ref.v vhdl_edge_cofactor
dut.vhd
