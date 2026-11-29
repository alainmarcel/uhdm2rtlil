// Hierarchical references Surelog left "Unresolved hierarchical reference"
// (UH0725), rejecting the read: a variable of a named block of a process,
// a path whose head is a named block declared later, a head naming another
// top-level instance, and a named event.  The shapes are in hier_refs.sv,
// read only by test_structural.ys -- the read is the gate (they are
// simulation constructs); the workflow reads this trivial DUT.
module hier_ref_named_block(input a, output y);
  assign y = a;
endmodule
