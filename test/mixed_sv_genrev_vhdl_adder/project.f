# SV wrapper (two parameter levels, generate-loop bit reversals undone by a
# second loop, a double streaming reversal) around a VHDL registered adder.
# Reference: GHDL's synthesis of the core ALONE, renamed to the SV top
# (# ghdl:), proved port to port in test_structural.ys.
# top: mixed_sv_genrev_vhdl_adder
# mode: uhdm-only
# ghdl: mixed_sv_genrev_vhdl_adder -gW=8 vcore.vhd -e addreg_core
# simref: ghdl_ref.v mixed_sv_genrev_vhdl_adder
vcore.vhd
top.sv
