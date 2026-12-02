// Clocks used as data, and clocks computed from data.
module clkdata (
    input  logic       clk_a,
    input  logic       clk_b,
    input  logic       en,
    input  logic [3:0] d,
    output logic [7:0] y
);
    logic b_q;
    always_ff @(posedge clk_b) b_q <= d[0];

    // CLKDATA 1 (clock_as_data): clk_b is a clock here, and is sampled
    logic s1;
    always_ff @(posedge clk_a) s1 <= clk_b;

    // CLKDATA 2 (clock_as_data): the same through logic
    logic s2;
    always_ff @(posedge clk_a) s2 <= clk_b & en;

    // CLKDATA 3 (data_as_clock): a clock computed from two register outputs
    logic q1, q2, gen_clk;
    always_ff @(posedge clk_a) begin
        q1 <= d[1];
        q2 <= d[2];
    end
    assign gen_clk = q1 & q2;
    logic [1:0] g_q;
    always_ff @(posedge gen_clk) g_q <= d[1:0];

    // fine: a divided clock is a register output taken as it is
    logic t, v_q;
    always_ff @(posedge clk_a) t <= ~t;
    always_ff @(posedge t) v_q <= d[3];

    // fine: a gated clock has a root of its own (clkgate looks at the gating)
    logic en_l, gclk, w_q;
    always_latch if (!clk_a) en_l = en;
    assign gclk = clk_a & en_l;
    always_ff @(posedge gclk) w_q <= d[0];

    assign y = {s1, s2, v_q, w_q, b_q, 1'b0, g_q};
endmodule
