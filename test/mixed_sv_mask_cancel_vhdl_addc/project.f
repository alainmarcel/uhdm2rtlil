# SV wrapper: XOR masks and constant ties that cancel, undone bit by
# bit in a generate loop, around a VHDL adder with carries.
# Reference: GHDL's synthesis of the VHDL core ALONE, renamed to the SV
# top (# ghdl:), proved port to port in test_structural.ys.
# top: mixed_sv_mask_cancel_vhdl_addc
# mode: uhdm-only
# ghdl: mixed_sv_mask_cancel_vhdl_addc vcore.vhd -e addc_core
# simref: ghdl_ref.v mixed_sv_mask_cancel_vhdl_addc
vcore.vhd
top.sv
