# A VHDL-only design through the whole flow: Surelog's VHDL builder ->
# UHDM -> read_uhdm.  read_verilog / read_slang / Verilator cannot read
# VHDL, so the reference is GHDL's own synthesis of the same entity
# (ghdl_ref.sh writes ghdl_ref.v from the `# ghdl:` line): the miter in
# test_structural.ys and the Verilator co-sim (# simref) both use it.
# top: vhdl_counter
# mode: uhdm-only
# ghdl: vhdl_counter dut.vhd -e vhdl_counter
# simref: ghdl_ref.v vhdl_counter
dut.vhd
