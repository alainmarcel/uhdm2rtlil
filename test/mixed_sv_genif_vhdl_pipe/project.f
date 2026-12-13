# SV wrapper: a generate-if chain (never-taken narrow core with an open
# output, never-taken extra register) around a VHDL two-stage pipeline.
# Reference: GHDL's synthesis of the VHDL core ALONE, renamed to the SV
# top (# ghdl:), proved port to port in test_structural.ys.
# top: mixed_sv_genif_vhdl_pipe
# mode: uhdm-only
# ghdl: mixed_sv_genif_vhdl_pipe -gW=6 vcore.vhd -e pipe2_core
# simref: ghdl_ref.v mixed_sv_genif_vhdl_pipe
vcore.vhd
top.sv
