# SV wrapper: streaming-operator byte and bit reversals applied twice,
# around a VHDL byte swapper.
# Reference: GHDL's synthesis of the VHDL core ALONE, renamed to the SV
# top (# ghdl:), proved port to port in test_structural.ys.
# top: mixed_sv_stream_vhdl_bswap
# mode: uhdm-only
# ghdl: mixed_sv_stream_vhdl_bswap vcore.vhd -e bswap_core
# simref: ghdl_ref.v mixed_sv_stream_vhdl_bswap
vcore.vhd
top.sv
