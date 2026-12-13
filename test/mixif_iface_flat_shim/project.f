# VHDL -> SV module with an INTERFACE port, through a flat-port SV shim (the standard workaround).
# Reference: read_slang of the SystemVerilog side alone (svcore.sv, top alu_flat).
# top: mixif_iface_flat_shim
# mode: uhdm-only
# simref: svcore.sv alu_flat
svcore.sv
top.vhd
