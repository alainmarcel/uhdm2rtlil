// Instances: direction comes from the child module, per bit of each port.
module leaf (
    input  logic [3:0] i,
    output logic [3:0] o,
    output logic       flag
);
    assign o    = ~i;
    assign flag = &i;
endmodule

module hier (
    input  logic [3:0] a,              // unused [3]: bits 0..2 are read, bit 3 is not
    output logic [3:0] y,
    output logic       par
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

    // An undriven signal that only feeds unused logic cannot corrupt anything:
    // `ghost` is not reported (only with -all), `dropped` is unused.
    logic ghost;
    logic dropped;
    assign dropped = ~ghost;
endmodule
