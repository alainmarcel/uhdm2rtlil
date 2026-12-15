# A memory of VHDL records: field writes and reads (#2090), proved against
# GHDL's synthesis (the read precedes the write, so there is no write-through
# for GHDL's synthesis to drop).
# top: vhdl_record_mem_field
# mode: uhdm-only
# ghdl: vhdl_record_mem_field dut.vhd -e vhdl_record_mem_field
# simref: ghdl_ref.v vhdl_record_mem_field
dut.vhd
