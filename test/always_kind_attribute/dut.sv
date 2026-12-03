// always_latch processes carry the attribute of the same name, as
// read_verilog sets it (issue #1743): proc_dlatch and checkrtl read it to
// tell an intended latch from one inferred by a forgotten `else`.  An
// always_comb is deliberately NOT marked (see process.cpp).
module dut (input logic en, input logic d, input logic [1:0] s,
            output logic q, output logic [1:0] c);
  always_latch if (en) q = d;
  always_comb c = s ^ 2'b01;
endmodule
