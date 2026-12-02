// Places where the RTL puts `x` on a signal.
module xsource (
    input  logic       en,
    input  logic [1:0] sel,
    input  logic [3:0] d,
    output logic [3:0] y
);
    // XSOURCE 1 (assign): a default that gives x for the values not listed
    logic a;
    always_comb
        case (sel)
            2'd0:    a = d[0];
            2'd1:    a = d[1];
            default: a = 1'bx;
        endcase

    // XSOURCE 2 (constant): tied to x
    logic b;
    assign b = 1'bx;

    // XSOURCE 3 (cell): an x arm in a conditional expression
    logic c;
    assign c = en ? d[2] : 1'bx;

    // fine: the x is overwritten on every path
    logic e;
    always_comb begin
        e = 1'bx;
        if (en) e = d[0];
        else    e = d[1];
    end

    // fine: an x on a signal nothing uses (reported only with -all)
    logic dead;
    assign dead = 1'bx;

    assign y = {a, b, c, e};
endmodule
