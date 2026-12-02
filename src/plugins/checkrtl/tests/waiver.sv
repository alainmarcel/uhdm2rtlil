// The `unused` naming convention: a signal copied into a name containing
// "unused" is deliberately not read, and neither name is reported.
module waiver (
    input  logic [3:0] a,
    output logic       y
);
    logic [3:0] probe;               // fine: waived through unused_probe
    logic [3:0] unused_probe;        // fine: named *unused*
    logic [3:0] orphan;              // unused: computed, never read, not waived

    assign probe        = ~a;
    assign unused_probe = probe;
    assign orphan       = a + 4'd1;
    assign y            = a[0];
endmodule
