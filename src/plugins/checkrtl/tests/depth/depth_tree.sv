// What `depth` must not overestimate.
//
//  * `wide`: an OR of 16 terms written as one chain is 15 `$or` cells in a
//    row, but any synthesis tool balances it: 4 levels, plus the `$eq` in
//    front of each term = 5.
//  * `u_two`: a child with a long path from `slow` (13 levels) and a short
//    one from `fast` (1 level) to the same output.  The signal on `fast`
//    is already 3 levels deep: the longest path is the 13 levels from
//    `slow`, not 3 + 13.
//  * the three registers `g0`, `g1`, `g2` capture the same cone: one finding.
module two_paths (
    input  logic [7:0] slow,
    input  logic       fast,
    output logic       y
);
    logic [7:0] s [0:12];
    assign s[0] = slow;
    for (genvar i = 0; i < 12; i++) begin : g
        assign s[i+1] = s[i] + 8'd1;
    end
    assign y = s[12][0] ^ fast;
endmodule

module depth_tree (
    input  logic        clk,
    input  logic [3:0]  sel,
    input  logic [7:0]  a,
    input  logic        b,
    output logic        y_wide,
    output logic        y_two,
    output logic        g0, g1, g2
);
    logic [3:0] sel_q;
    logic [7:0] a_q;
    logic       b_q;
    always_ff @(posedge clk) begin
        sel_q <= sel;
        a_q   <= a;
        b_q   <= b;
    end

    logic wide;
    assign wide = sel_q == 4'd0  || sel_q == 4'd1  || sel_q == 4'd2  || sel_q == 4'd3  ||
                  sel_q == 4'd4  || sel_q == 4'd5  || sel_q == 4'd6  || sel_q == 4'd7  ||
                  sel_q == 4'd8  || sel_q == 4'd9  || sel_q == 4'd10 || sel_q == 4'd11 ||
                  sel_q == 4'd12 || sel_q == 4'd13 || sel_q == 4'd14 || sel_q == 4'd15;
    always_ff @(posedge clk) y_wide <= wide;

    // 3 levels on the way to `fast`
    logic f1, f2, f3, two;
    assign f1 = ~b_q;
    assign f2 = f1 & a_q[1];
    assign f3 = f2 | a_q[2];
    two_paths u_two (.slow(a_q), .fast(f3), .y(two));
    always_ff @(posedge clk) y_two <= two;

    // one cone, three registers
    logic c1, c2, c3;
    assign c1 = ~b_q;
    assign c2 = c1 & a_q[3];
    assign c3 = c2 | a_q[4];
    always_ff @(posedge clk) begin
        g0 <= c3;
        g1 <= ~c3;
        g2 <= c3 ^ a_q[5];
    end
endmodule
