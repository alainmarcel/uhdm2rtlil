// A set or reset that is also a clock.

// The flop two levels down is clocked by whatever comes in.
module leaf (input logic c, input logic d, output logic q);
    always_ff @(posedge c) q <= d;
endmodule

module mid (input logic c, input logic d, output logic q);
    leaf u_leaf (.c(c), .d(d), .q(q));
endmodule

module rstclk (
    input  logic       clk,
    input  logic       rst_n,
    input  logic       strobe,
    input  logic       por,
    input  logic [3:0] d,
    output logic [4:0] y
);
    // fine: an ordinary flop
    always_ff @(posedge clk or negedge rst_n)
        if (!rst_n) y[0] <= 1'b0;
        else y[0] <= d[0];

    // RSTCLK 1 (net): `strobe` clocks one flop and sets another
    always_ff @(posedge strobe) y[1] <= d[1];
    always_ff @(posedge clk or posedge strobe)
        if (strobe) y[2] <= 1'b1;
        else y[2] <= d[2];

    // RSTCLK 2 (domain): `por` resets a flop here and, through two levels
    // of hierarchy and an inverter, clocks one below
    always_ff @(posedge clk or posedge por)
        if (por) y[3] <= 1'b0;
        else y[3] <= d[3];
    mid u_mid (.c(~por), .d(d[0]), .q(y[4]));
endmodule
