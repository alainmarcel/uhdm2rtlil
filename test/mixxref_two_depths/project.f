# The same SV module at two depths (under SV and under VHDL) with two different overrides.
# Oracle: read_slang of svref.sv, the same hierarchy written in SystemVerilog
# alone with every override in place (top ref_top).
# top: mixxref_two_depths
# mode: uhdm-only
# simref: svref.sv ref_top
leaf.sv
vmid.vhd
top.sv
