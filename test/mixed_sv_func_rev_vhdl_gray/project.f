# SV wrapper: reversing functions applied in pairs (one with an output
# argument), around a VHDL Gray encoder/decoder.
# Reference: GHDL's synthesis of the VHDL core ALONE, renamed to the SV
# top (# ghdl:), proved port to port in test_structural.ys.
# top: mixed_sv_func_rev_vhdl_gray
# mode: uhdm-only
# ghdl: mixed_sv_func_rev_vhdl_gray -gW=9 vcore.vhd -e gray_core
# simref: ghdl_ref.v mixed_sv_func_rev_vhdl_gray
vcore.vhd
top.sv
