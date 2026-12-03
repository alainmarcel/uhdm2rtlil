// Cases found on OpenTitan Earlgrey.

// One flop.  A synchronizer is two instances of it, one per stage: the
// second stage of the first flop is in another instance.
module flop_stage (input logic clk, input logic d, output logic q);
    always_ff @(posedge clk) q <= d;
endmodule

module two_stage (input logic clk, input logic d, output logic q);
    logic mid;
    flop_stage u_s1 (.clk(clk), .d(d), .q(mid));
    flop_stage u_s2 (.clk(clk), .d(mid), .q(q));
endmodule

// The same with the first stage used by logic too: not a synchronizer.
module one_stage_used (input logic clk, input logic d, input logic en, output logic q, output logic early);
    logic mid;
    flop_stage u_s1 (.clk(clk), .d(d), .q(mid));
    flop_stage u_s2 (.clk(clk), .d(mid), .q(q));
    assign early = mid & en;
endmodule

module icg (input logic clk, input logic en, output logic gclk);
    logic en_l;
    always_latch if (!clk) en_l = en;
    assign gclk = clk & en_l;
endmodule

module capture (input logic clk, input logic d, output logic q);
    always_ff @(posedge clk) q <= d;
endmodule

module cdc_stages (
    input  logic       clk_a,
    input  logic       clk_b,
    input  logic [3:0] d,
    output logic [5:0] y
);
    logic a_q, a_q2, b_q, b_en;
    always_ff @(posedge clk_a) a_q <= d[0];
    always_ff @(posedge clk_a) a_q2 <= d[1];
    always_ff @(posedge clk_b) b_q <= d[2];
    always_ff @(posedge clk_b) b_en <= d[3];

    // fine: a synchronizer made of two instances of a flop module
    two_stage u_two (.clk(clk_b), .d(a_q), .q(y[0]));

    // CDC 1: the first stage is also used by logic
    one_stage_used u_used (.clk(clk_b), .d(a_q), .en(b_q), .q(y[1]), .early(y[2]));

    // fine: clk_a gated by an enable that a flop of clk_b computes is still
    // clk_a, not a clock of its own made of both.  (The enable is not a
    // register input: `cdc` does not look at it.)
    logic clk_a_gated, g_q;
    icg u_icg (.clk(clk_a), .en(b_en), .gclk(clk_a_gated));
    always_ff @(posedge clk_a_gated) g_q <= a_q2;
    assign y[3] = g_q;

    // CDC 2: the signal carries both clocks; for a flop of clk_a the
    // crossing is b_q, and that is the register the finding names.
    capture u_cap (.clk(clk_a), .d(a_q2 & b_q), .q(y[4]));

    // fine: a flop of clk_a reset asynchronously by a reset that a flop of
    // clk_b generates.  The reset is not data the flop captures, and what
    // comes out of the flop is clk_a (`rstsync` is the rule about resets).
    logic rst_b, r_q, r_q2;
    always_ff @(posedge clk_b) rst_b <= d[3];
    always_ff @(posedge clk_a or posedge rst_b)
        if (rst_b) r_q <= 1'b0;
        else r_q <= d[0];
    // ... and the same with an active-low reset, tested as `!rst_bn`
    logic rst_bn, n_q;
    always_ff @(posedge clk_b) rst_bn <= d[2];
    always_ff @(posedge clk_a or negedge rst_bn)
        if (!rst_bn) n_q <= 1'b0;
        else n_q <= d[1];
    always_ff @(posedge clk_a) r_q2 <= r_q & a_q & n_q;
    assign y[5] = r_q2;
endmodule
