// read_sv defines the YOSYS macro, as read_verilog and Verific do.  The
// macro is exercised in yosys_macro.sv, which only test_structural.ys reads
// with read_sv: the workflow reads dut.sv through the Surelog binary, which
// does not define it, so using the macro here would make the read_uhdm and
// read_verilog sides see different sources.
module read_sv_defines_yosys(input logic a, output logic y);
  assign y = ~a;
endmodule
