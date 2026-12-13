# SV wrapper: port widths from $clog2, the result widened and truncated,
# around a VHDL leading-zero counter (a loop with an early-out flag).
# Reference: GHDL's synthesis of the VHDL core ALONE, renamed to the SV
# top (# ghdl:), proved port to port in test_structural.ys.
# top: mixed_sv_clog2_vhdl_lzc
# mode: uhdm-only
# ghdl: mixed_sv_clog2_vhdl_lzc vcore.vhd -e lzc_core
# simref: ghdl_ref.v mixed_sv_clog2_vhdl_lzc
vcore.vhd
top.sv
