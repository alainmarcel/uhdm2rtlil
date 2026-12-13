# SV wrapper: generics computed by expressions (a product divided back,
# a $clog2 round trip) on a VHDL core that itself instantiates a sub-entity
# in a for-generate.
# Reference: GHDL's synthesis of the VHDL core ALONE, renamed to the SV
# top (# ghdl:), proved port to port in test_structural.ys.
# top: mixed_sv_param_expr_vhdl_subent
# mode: uhdm-only
# ghdl: mixed_sv_param_expr_vhdl_subent -gLANES=3 -gLW=5 vcore.vhd -e absv_core
# simref: ghdl_ref.v mixed_sv_param_expr_vhdl_subent
vcore.vhd
top.sv
