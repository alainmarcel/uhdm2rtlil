// Signals connected to ports of another width.
module child (input logic [7:0] a, output logic [7:0] y);
    assign y = ~a;
endmodule

module portwidth (
    input  logic [3:0]  n,
    input  logic [7:0]  b,
    output logic [3:0]  yn,
    output logic [7:0]  yb,
    output logic [7:0]  yc
);
    // PORTWIDTH 1 (input): a 4-bit signal on an 8-bit input
    // PORTWIDTH 2 (output): a 4-bit signal on an 8-bit output
    logic [3:0] t1;
    child u_narrow (.a(n), .y(t1));
    assign yn = t1;

    // fine: the widths match
    child u_ok (.a(b), .y(yb));

    // fine: part selects and an open output
    logic [7:0] t3;
    child u_sel  (.a({b[3:0], b[7:4]}), .y(t3));
    child u_open (.a(t3), .y());
    assign yc = t3;
endmodule
