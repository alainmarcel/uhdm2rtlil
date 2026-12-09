# Mixed language through the whole flow: SystemVerilog (top.sv)
# instantiating a VHDL entity (vreg.vhd) that uses a VHDL package
# (pkg.vhd).  read_verilog / read_slang / Verilator cannot read VHDL, so
# the reference keeps top.sv and swaps the entity for GHDL's synthesis of
# it, one netlist per generic value (ghdl_ref.sh -> ghdl_ref.v, selected
# by vreg_shim.sv): the miter in test_structural.ys and the Verilator
# co-sim (# simref) both use it.
# top: sv_top
# mode: uhdm-only
# ghdl: vreg_w8 -gW=8 pkg.vhd vreg.vhd -e vreg
# ghdl: vreg_w4 -gW=4 pkg.vhd vreg.vhd -e vreg
# simref: ghdl_ref.v vreg_shim.sv top.sv sv_top
pkg.vhd
vreg.vhd
top.sv
