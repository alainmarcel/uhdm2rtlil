# A procedure called from a case arm writes a process variable (#2091),
# proved against GHDL's synthesis.
# top: vhdl_proc_call_in_case_arm
# mode: uhdm-only
# ghdl: vhdl_proc_call_in_case_arm dut.vhd -e vhdl_proc_call_in_case_arm
# simref: ghdl_ref.v vhdl_proc_call_in_case_arm
dut.vhd
