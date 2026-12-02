// Reset domain crossings.  Everything here is in ONE clock domain: the
// problem is a flop whose asynchronous reset can fire while another flop,
// not reset by it, is sampling its output.

// A launching flop with an asynchronous reset.
module r_tx (input logic clk, input logic rst_n, input logic d, output logic q);
    always_ff @(posedge clk or negedge rst_n)
        if (!rst_n) q <= 1'b0;
        else        q <= d;
endmodule

// One flop, then logic.  Its reset is whatever the parent connects.
module r_rx (input logic clk, input logic rst_n, input logic d, input logic en, output logic q);
    logic r;
    always_ff @(posedge clk or negedge rst_n)
        if (!rst_n) r <= 1'b0;
        else        r <= d;
    assign q = r & en;
endmodule

// A reset synchronizer: asynchronous assertion, synchronous release.
module rst_sync (input logic clk, input logic arst_n, output logic rst_n);
    logic m;
    always_ff @(posedge clk or negedge arst_n)
        if (!arst_n) begin
            m     <= 1'b0;
            rst_n <= 1'b0;
        end else begin
            m     <= 1'b1;
            rst_n <= m;
        end
endmodule

// The same thing under a name that is not recognised as a synchronizer.
module reset_release (input logic clk, input logic arst_n, output logic rst_n);
    logic m;
    always_ff @(posedge clk or negedge arst_n)
        if (!arst_n) begin
            m     <= 1'b0;
            rst_n <= 1'b0;
        end else begin
            m     <= 1'b1;
            rst_n <= m;
        end
endmodule

module rdc (
    input  logic       clk,
    input  logic       rst_a_n,
    input  logic       rst_b_n,
    input  logic       en,
    input  logic [7:0] d,
    output logic [11:0] y
);
    // launching flops
    logic a_q;                       // reset by rst_a_n
    always_ff @(posedge clk or negedge rst_a_n)
        if (!rst_a_n) a_q <= 1'b0;
        else          a_q <= d[0];
    logic n_q;                       // no asynchronous reset
    always_ff @(posedge clk) n_q <= d[1];

    // RDC 1: launched under rst_a_n, captured by a flop reset by rst_b_n
    logic b1;
    always_ff @(posedge clk or negedge rst_b_n)
        if (!rst_b_n) b1 <= 1'b0;
        else          b1 <= a_q;
    assign y[0] = b1 & en;

    // RDC 2: captured by a flop with no asynchronous reset, through logic
    logic b2;
    always_ff @(posedge clk) b2 <= a_q ^ d[2];
    assign y[1] = b2;

    // RDC 3: across modules: r_tx is reset by rst_a_n, r_rx by rst_b_n
    logic t3;
    r_tx u_tx3 (.clk(clk), .rst_n(rst_a_n), .d(d[3]), .q(t3));
    r_rx u_rx3 (.clk(clk), .rst_n(rst_b_n), .d(t3), .en(en), .q(y[2]));

    // RDC 4: the capturing flop is reset by a reset that synchronous logic
    // generates, which is a reset source of its own
    logic soft_rst;
    always_ff @(posedge clk) soft_rst <= d[4];
    logic b4;
    always_ff @(posedge clk or posedge soft_rst)
        if (soft_rst) b4 <= 1'b0;
        else          b4 <= a_q;
    assign y[3] = b4 | en;

    // fine: the same reset on both sides
    logic c1;
    always_ff @(posedge clk or negedge rst_a_n)
        if (!rst_a_n) c1 <= 1'b0;
        else          c1 <= a_q;
    assign y[4] = c1 & en;

    // fine: the launching flop has no asynchronous reset
    logic c2;
    always_ff @(posedge clk or negedge rst_b_n)
        if (!rst_b_n) c2 <= 1'b0;
        else          c2 <= n_q;
    assign y[5] = c2 & en;

    // fine: the capturing flop is reset by rst_a_n OR rst_b_n, so it is
    // reset whenever the launching one is
    logic rst_ab_n, c3;
    assign rst_ab_n = rst_a_n & rst_b_n;
    always_ff @(posedge clk or negedge rst_ab_n)
        if (!rst_ab_n) c3 <= 1'b0;
        else           c3 <= a_q;
    assign y[6] = c3 & en;

    // fine: two flops back to back in the receiving reset domain
    logic s1, s2;
    always_ff @(posedge clk or negedge rst_b_n)
        if (!rst_b_n) begin
            s1 <= 1'b0;
            s2 <= 1'b0;
        end else begin
            s1 <= a_q;
            s2 <= s1;
        end
    assign y[7] = s2 & en;

    // fine: both modules get the same reset from the parent
    logic t5;
    r_tx u_tx5 (.clk(clk), .rst_n(rst_a_n), .d(d[5]), .q(t5));
    r_rx u_rx5 (.clk(clk), .rst_n(rst_a_n), .d(t5), .en(en), .q(y[8]));

    // fine: a reset that went through a reset synchronizer is still that
    // reset.  r_tx gets rst_a_n itself, r_rx the synchronized version.
    logic rst_a_sync_n, t6;
    rst_sync u_rsync (.clk(clk), .arst_n(rst_a_n), .rst_n(rst_a_sync_n));
    r_tx u_tx6 (.clk(clk), .rst_n(rst_a_n),      .d(d[6]), .q(t6));
    r_rx u_rx6 (.clk(clk), .rst_n(rst_a_sync_n), .d(t6), .en(en), .q(y[9]));

    // fine: the same through a reset synchronizer that is not named as one
    logic rst_a_rel_n, t7;
    reset_release u_rel (.clk(clk), .arst_n(rst_a_n), .rst_n(rst_a_rel_n));
    r_tx u_tx7 (.clk(clk), .rst_n(rst_a_rel_n), .d(d[7]), .q(t7));
    r_rx u_rx7 (.clk(clk), .rst_n(rst_a_n),     .d(t7), .en(en), .q(y[10]));

    assign y[11] = 1'b0;
endmodule
