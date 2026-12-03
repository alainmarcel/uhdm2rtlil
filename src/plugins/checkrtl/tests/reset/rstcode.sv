// Reset coding, after Cummings, Mills and Golson (SNUG 2003).

// RSTENABLE 1: a follower flop in the block of a synchronously reset one
module rc_follow_sync (output logic q2, input logic d, clk, rst_n);
    logic q1;
    always_ff @(posedge clk)
        if (!rst_n) q1 <= 1'b0;
        else begin
            q1 <= d;
            q2 <= q1;
        end
endmodule

// RSTENABLE 2: the same with an asynchronous reset
module rc_follow_async (output logic q2, input logic d, clk, rst_n);
    logic q1;
    always_ff @(posedge clk or negedge rst_n)
        if (!rst_n) q1 <= 1'b0;
        else begin
            q1 <= d;
            q2 <= q1;
        end
endmodule

// fine: the follower has a block of its own; an enable is not a reset
module rc_follow_ok (output logic q2, q3, input logic d, en, clk, rst_n);
    logic q1;
    always_ff @(posedge clk or negedge rst_n)
        if (!rst_n) q1 <= 1'b0;
        else        q1 <= d;
    always_ff @(posedge clk) q2 <= q1;
    always_ff @(posedge clk or negedge rst_n)
        if (!rst_n)  q3 <= 1'b0;
        else if (en) q3 <= q1;
endmodule

// RSTGLITCH: an asynchronous reset decoded from a counter
module rc_glitch (output logic q, q_ok, input logic d, clk, arst_n, test_i);
    logic [3:0] cnt;
    logic       srst_n;
    always_ff @(posedge clk or negedge arst_n)
        if (!arst_n) cnt <= '0;
        else         cnt <= cnt + 4'd1;
    wire bad_rst_n = !(cnt == 4'd9);
    always_ff @(posedge clk or negedge bad_rst_n)
        if (!bad_rst_n) q <= 1'b0;
        else            q <= d;
    // fine: one register output, combined with an input
    always_ff @(posedge clk or negedge arst_n)
        if (!arst_n) srst_n <= 1'b0;
        else         srst_n <= 1'b1;
    wire ok_rst_n = srst_n | test_i;
    always_ff @(posedge clk or negedge ok_rst_n)
        if (!ok_rst_n) q_ok <= 1'b0;
        else           q_ok <= d;
endmodule

// RSTMIX: one net, both polarities; and asynchronous for one flop,
// synchronous for another (-all)
module rc_mix (output logic q1, q2, q3, input logic d, clk, rst_n);
    always_ff @(posedge clk or negedge rst_n)
        if (!rst_n) q1 <= 1'b0;
        else        q1 <= d;
    always_ff @(posedge clk or posedge rst_n)
        if (rst_n) q2 <= 1'b0;
        else       q2 <= d;
    always_ff @(posedge clk)
        if (!rst_n) q3 <= 1'b0;
        else        q3 <= d;
endmodule

module rstcode (input logic d, en, clk, rst_n, test_i, output logic [8:0] y);
    rc_follow_sync  u1 (.q2(y[0]), .*);
    rc_follow_async u2 (.q2(y[1]), .*);
    rc_follow_ok    u3 (.q2(y[2]), .q3(y[3]), .*);
    rc_glitch       u4 (.q(y[4]), .q_ok(y[5]), .arst_n(rst_n), .*);
    rc_mix          u5 (.q1(y[6]), .q2(y[7]), .q3(y[8]), .*);
endmodule
