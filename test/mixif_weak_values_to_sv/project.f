# VHDL weak values ('H', 'L') crossing into SV logic (H -> 1, L -> 0).
# Reference: read_slang of the SystemVerilog side alone (svcore.sv, top alu_sv).
# top: mixif_weak_values_to_sv
# mode: uhdm-only
# simref: svcore.sv alu_sv
svcore.sv
svmid.sv
top.vhd
