// Instances: direction comes from the child module, per bit of each port.
module leaf (
    input  logic [3:0] i,
    output logic [3:0] o,
    output logic       flag
);
    assign o    = ~i;
    assign flag = &i;
endmodule

// `cfg` is read inside, and no instance connects it.
module gated (input logic d, input logic cfg, output logic q);
    assign q = d & cfg;
endmodule

module hier (
    input  logic [3:0] a,              // unused [3]: bits 0..2 are read, bit 3 is not
    output logic [3:0] y,
    output logic       par,
    output logic       gpar
);
    logic [3:0] feed;                // undriven [3:2]: only [1:0] is assigned, the instance reads all 4
    logic [3:0] mid;                 // fine
    logic       f0;                  // unused: instance output nobody reads
    logic [2:0] e;                   // undriven [1]: e[0] and e[2] are assigned
    logic [2:0] arr;                 // fine as a wire: every bit has a driver (the copy from e)

    assign feed[1:0] = a[1:0];
    leaf u0 (.i(feed), .o(mid), .flag(f0));
    leaf u1 (.i(mid),  .o(y),   .flag());

    // A copy is a directed edge, not an alias: `arr` is driven, `e[1]` is not.
    assign e[0] = a[0];
    assign e[2] = a[2];
    assign arr  = e;
    assign par  = ^arr;

    // Design level: what a port is worth depends on the instances.
    //   leaf.flag   is driven in `leaf`, and neither instance reads it
    //   gated.cfg   is read in `gated`, and neither instance connects it
    logic g0, g1;
    gated u2 (.d(a[0]), .cfg(), .q(g0));
    gated u3 (.d(a[1]), .cfg(), .q(g1));
    assign gpar = g0 ^ g1;

    // An undriven signal that only feeds unused logic cannot corrupt anything:
    // `ghost` is not reported (only with -all), `dropped` is unused.
    logic ghost;
    logic dropped;
    assign dropped = ~ghost;
endmodule
