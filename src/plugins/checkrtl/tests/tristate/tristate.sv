// Tri-state drivers.
module tristate (
    input  wire       en_a,
    input  wire       en_b,
    input  wire [1:0] sel,
    input  wire [3:0] d,
    inout  wire       bus1,
    inout  wire       bus2,
    inout  wire       bus3,
    inout  wire       pad,
    output wire       y
);
    // TRISTATE 1 (contention): two drivers, two unrelated enables
    assign bus1 = en_a ? d[0] : 1'bz;
    assign bus1 = en_b ? d[1] : 1'bz;

    // fine: a signal and its inverse
    assign bus2 = en_a  ? d[0] : 1'bz;
    assign bus2 = !en_a ? d[1] : 1'bz;

    // fine: one select compared with different constants
    assign bus3 = (sel == 2'd0) ? d[0] : 1'bz;
    assign bus3 = (sel == 2'd1) ? d[1] : 1'bz;
    assign bus3 = (sel == 2'd2) ? d[2] : 1'bz;

    // fine: a single driver on a pad
    assign pad = en_a ? d[3] : 1'bz;

    // TRISTATE 2 (internal): a tri-state that is not at a port
    wire inner;
    assign inner = en_b ? d[2] : 1'bz;
    assign y = inner & d[3];
endmodule
