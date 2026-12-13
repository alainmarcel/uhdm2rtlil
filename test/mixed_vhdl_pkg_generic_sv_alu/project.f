# VHDL wrapper (package-sized ports, a generic overridden through an
# intermediate entity, an aggregate swap, a to_unsigned/to_integer round
# trip) around a SystemVerilog ALU.  Reference: read_slang of the core
# ALONE at W=6, proved port to port in test_structural.ys.
# top: mixed_vhdl_pkg_generic_sv_alu
# mode: uhdm-only
svcore.sv
pkg.vhd
top.vhd
