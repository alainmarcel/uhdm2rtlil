// Latches: inferred by oversight, written on purpose, and none at all.
module latch (
    input  logic       en,
    input  logic [1:0] sel,
    input  logic [3:0] d,
    output logic [3:0] y
);
    // LATCH 1: an `if` with no `else`
    logic [3:0] a;
    always_comb
        if (en) a = d;

    // LATCH 2: a `case` with no `default`
    logic b;
    always_comb
        case (sel)
            2'd0: b = d[0];
            2'd1: b = d[1];
        endcase

    // LATCH 3: only bits [3:2] are forgotten in the else branch
    logic [3:0] c;
    always_comb
        if (en) c = d;
        else    c[1:0] = 2'b00;

    // intended: written as always_latch (only with -all)
    logic [3:0] hold;
    always_latch
        if (en) hold = d;

    // fine: a default before the condition
    logic [3:0] e;
    always_comb begin
        e = 4'd0;
        if (en) e = d;
    end

    // fine: every branch assigns
    logic f;
    always_comb
        case (sel)
            2'd0:    f = d[0];
            2'd1:    f = d[1];
            default: f = d[2];
        endcase

    // fine: no default, but the four items are every value of `sel`
    logic g;
    always_comb
        case (sel)
            2'd0: g = d[0];
            2'd1: g = d[1];
            2'd2: g = d[2];
            2'd3: g = d[3];
        endcase

    // fine: `unique case` says the items cover everything
    logic h;
    always_comb
        unique case (sel)
            2'd0: h = d[0];
            2'd1: h = d[1];
            2'd2: h = d[2];
        endcase

    // fine: a casez whose items, with their don't-cares, are every value
    logic k;
    always_comb
        casez (sel)
            2'b1?: k = d[0];
            2'b01: k = d[1];
            2'b00: k = d[2];
        endcase

    assign y = a ^ {3'b0, b} ^ c ^ hold ^ e ^ {3'b0, f} ^ {3'b0, g} ^ {3'b0, h} ^ {3'b0, k};
endmodule
