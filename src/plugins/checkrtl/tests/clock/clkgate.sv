// Clock gating: with a latch to hold the enable, and without.

// A proper clock-gating cell: the enable goes through a latch that is
// transparent while the clock is low.
module icg (input logic clk, input logic en, output logic gclk);
    logic en_l;
    always_latch if (!clk) en_l = en;
    assign gclk = clk & en_l;
endmodule

// A gate with no latch.
module and_gate (input logic clk, input logic en, output logic gclk);
    assign gclk = clk & en;
endmodule

module clkgate (
    input  logic       clk,
    input  logic       en,
    input  logic [5:0] d,
    output logic [5:0] y
);
    logic en_q;
    always_ff @(posedge clk) en_q <= en;

    // CLKGATE 1: gated by a flip-flop output, no latch
    logic g1;
    assign g1 = clk & en_q;
    always_ff @(posedge g1) y[0] <= d[0];

    // CLKGATE 2: gated by a raw input, no latch
    logic g2;
    assign g2 = clk & en;
    always_ff @(posedge g2) y[1] <= d[1];

    // CLKGATE 3: the gate is in a child module, and has no latch either
    logic g3;
    and_gate u_and (.clk(clk), .en(en_q), .gclk(g3));
    always_ff @(posedge g3) y[2] <= d[2];

    // fine: the enable is held by a latch
    logic en_l, g4;
    always_latch if (!clk) en_l = en_q;
    assign g4 = clk & en_l;
    always_ff @(posedge g4) y[3] <= d[3];

    // fine: a clock-gating cell with the latch inside
    logic g5;
    icg u_icg (.clk(clk), .en(en_q), .gclk(g5));
    always_ff @(posedge g5) y[4] <= d[4];

    // fine: not gated at all
    always_ff @(posedge clk) y[5] <= d[5];
endmodule
