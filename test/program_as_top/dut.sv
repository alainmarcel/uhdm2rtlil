// A `program` block that nothing instantiates is a top-level design unit
// (IEEE 1800 clause 24) with ports, variables, continuous assignments and
// initial blocks like a module.  Surelog lists it under AllPrograms only, so
// the reader imported an EMPTY design and `hierarchy -auto-top` failed with
// "Design has no top module" (40 Icarus ivtest rows in sv-tests:
// program_hello, sv_class*, sv_port_default*, sv_for_variable, ...).
program dut(input logic [7:0] a, b, output logic [7:0] y, output int k);
  int base;
  initial base = 3;
  assign y = a + b;
  assign k = 32'd7;
endprogram
