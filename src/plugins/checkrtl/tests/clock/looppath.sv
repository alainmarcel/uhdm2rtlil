// Clocks and resets that go through a combinational loop.
module looppath (
    input  logic       clk,
    input  logic       rst_n,
    input  logic       en,
    input  logic [3:0] d,
    output logic [3:0] y
);
    // LOOPPATH 1 (clock): a ring used as a clock
    logic osc;
    assign osc = ~osc & en;
    always_ff @(posedge osc) y[0] <= d[0];

    // LOOPPATH 2 (clock): the loop is upstream of a gate
    logic fb, gated;
    assign fb    = fb ^ d[3];
    assign gated = clk & fb;
    always_ff @(posedge gated) y[1] <= d[1];

    // LOOPPATH 3 (reset): a reset that holds itself
    logic sticky;
    assign sticky = sticky | ~rst_n;
    always_ff @(posedge clk or posedge sticky)
        if (sticky) y[2] <= 1'b0;
        else        y[2] <= d[2];

    // fine: ordinary clock and reset
    always_ff @(posedge clk or negedge rst_n)
        if (!rst_n) y[3] <= 1'b0;
        else        y[3] <= d[3];
endmodule
