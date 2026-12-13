# SV wrapper: a descending generate loop of 1-bit instances of the VHDL
# mux, each bit re-assembled into the 10-bit bus.
# Reference: GHDL's synthesis of the VHDL core ALONE, renamed to the SV
# top (# ghdl:), proved port to port in test_structural.ys.
# top: mixed_sv_bitinst_vhdl_mux2
# mode: uhdm-only
# ghdl: mixed_sv_bitinst_vhdl_mux2 -gW=10 vcore.vhd -e mux2_core
# simref: ghdl_ref.v mixed_sv_bitinst_vhdl_mux2
vcore.vhd
top.sv
