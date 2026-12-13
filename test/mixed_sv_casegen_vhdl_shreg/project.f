# SV wrapper: a case generate on the depth, generics passed by name in a
# different order and from $bits, around a VHDL shift register.
# Reference: GHDL's synthesis of the VHDL core ALONE, renamed to the SV
# top (# ghdl:), proved port to port in test_structural.ys.
# top: mixed_sv_casegen_vhdl_shreg
# mode: uhdm-only
# ghdl: mixed_sv_casegen_vhdl_shreg -gW=5 -gN=3 vcore.vhd -e shreg_core
# simref: ghdl_ref.v mixed_sv_casegen_vhdl_shreg
vcore.vhd
top.sv
