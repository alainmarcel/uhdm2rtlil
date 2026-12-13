# A run-once process (an initial) through read_uhdm's interpreter: variable
# initializers, a VHDL for range fixed on entry, and a call over the
# process's variables.  GHDL's synthesis rejects a run-once process, so the
# reference value (k = 198) comes from `ghdl -r`; test_structural.ys
# asserts it.
# top: vhdl_run_once_vars
# mode: uhdm-only
dut.vhd
