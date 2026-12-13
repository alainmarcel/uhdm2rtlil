# SV wrapper: inputs carried by an interface (an unpacked array member and
# modports) into a submodule that instantiates the VHDL 4:1 mux.
# Reference: GHDL's synthesis of the VHDL core ALONE, renamed to the SV
# top (# ghdl:), proved port to port in test_structural.ys.
# top: mixed_sv_iface_vhdl_mux
# mode: uhdm-only
# ghdl: mixed_sv_iface_vhdl_mux vcore.vhd -e mux4_core
# simref: ghdl_ref.v mixed_sv_iface_vhdl_mux
vcore.vhd
top.sv
