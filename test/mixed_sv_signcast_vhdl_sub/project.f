# SV wrapper: $signed/$unsigned casts and sign extensions that cancel,
# around a VHDL signed subtractor with signed-typed ports.
# Reference: GHDL's synthesis of the VHDL core ALONE, renamed to the SV
# top (# ghdl:), proved port to port in test_structural.ys.
# top: mixed_sv_signcast_vhdl_sub
# mode: uhdm-only
# ghdl: mixed_sv_signcast_vhdl_sub vcore.vhd -e ssub_core
# simref: ghdl_ref.v mixed_sv_signcast_vhdl_sub
vcore.vhd
top.sv
