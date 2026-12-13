# SV wrapper: bit-typed and int-typed intermediates and casts, around a
# VHDL absolute difference whose ports are typed unsigned and std_ulogic.
# Reference: GHDL's synthesis of the VHDL core ALONE, renamed to the SV
# top (# ghdl:), proved port to port in test_structural.ys.
# top: mixed_sv_typed_ports_vhdl_absdiff
# mode: uhdm-only
# ghdl: mixed_sv_typed_ports_vhdl_absdiff vcore.vhd -e absdiff_core
# simref: ghdl_ref.v mixed_sv_typed_ports_vhdl_absdiff
vcore.vhd
top.sv
