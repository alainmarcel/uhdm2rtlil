// One clock per module (Cummings, SNUG 2008, section 6.3).
module oc_sync (input logic clk, input logic d, output logic q);
    logic q1;
    always_ff @(posedge clk) {q, q1} <= {q1, d};
endmodule

// fine: one clock
module oc_a (input logic clk_a, input logic d, output logic q);
    always_ff @(posedge clk_a) q <= d;
endmodule

// FINDING: registers in clk_a and clk_b
module oc_mixed (input logic clk_a, clk_b, input logic d, output logic q);
    logic a_q, b_q1;
    always_ff @(posedge clk_a) a_q <= d;
    always_ff @(posedge clk_b) {q, b_q1} <= {b_q1, a_q};
endmodule

// fine: two clocks come in, but the registers are in the modules below
module oc_wrap (input logic clk_a, clk_b, input logic d, output logic q);
    logic a_q;
    oc_a    u_a (.clk_a, .d, .q(a_q));
    oc_sync u_s (.clk(clk_b), .d(a_q), .q);
endmodule

// The top module may have several clocks.
module oneclock (input logic clk_a, clk_b, input logic d, output logic [2:0] y);
    logic t;
    always_ff @(posedge clk_a) t <= d;
    always_ff @(posedge clk_b) y[2] <= y[0];
    oc_mixed u_m (.clk_a, .clk_b, .d(t), .q(y[0]));
    oc_wrap  u_w (.clk_a, .clk_b, .d(t), .q(y[1]));
endmodule
