// Combinational depth, across module boundaries.

// 3 levels from a to y, no register
module stage (input logic [7:0] a, input logic [7:0] k, output logic [7:0] y);
    logic [7:0] t1, t2;
    assign t1 = a + k;
    assign t2 = t1 ^ k;
    assign y  = t2 - 8'd1;
endmodule

// registers its input, then 2 levels to its output
module launch (input logic clk, input logic [7:0] d, output logic [7:0] q);
    logic [7:0] r;
    always_ff @(posedge clk) r <= d;
    assign q = (r + 8'd3) & 8'h7f;
endmodule

module depth (
    input  logic       clk,
    input  logic [7:0] d,
    input  logic [7:0] k,
    output logic [7:0] y_long,
    output logic [7:0] y_short
);
    // 2 levels inside u_l, then 3 stages of 3 levels, captured by a register:
    // 11 levels, through 4 instances
    logic [7:0] l, s1, s2, s3;
    launch u_l  (.clk(clk), .d(d), .q(l));
    stage  u_s1 (.a(l),  .k(k), .y(s1));
    stage  u_s2 (.a(s1), .k(k), .y(s2));
    stage  u_s3 (.a(s2), .k(k), .y(s3));
    always_ff @(posedge clk) y_long <= s3;

    // 1 level
    always_ff @(posedge clk) y_short <= d + k;
endmodule
