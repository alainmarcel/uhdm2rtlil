# SV wrapper: an SV package sizes the ports and the generics (one through
# $bits of a port), around a VHDL multiply-accumulate register.
# Reference: GHDL's synthesis of the VHDL core ALONE, renamed to the SV
# top (# ghdl:), proved port to port in test_structural.ys.
# top: mixed_sv_pkg_width_vhdl_mac
# mode: uhdm-only
# ghdl: mixed_sv_pkg_width_vhdl_mac -gW=5 -gAW=12 vcore.vhd -e mac_core
# simref: ghdl_ref.v mixed_sv_pkg_width_vhdl_mac
vcore.vhd
top.sv
