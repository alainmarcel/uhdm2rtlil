// Clock domain crossing is a property of the DESIGN: what a module's clock
// pins are, and where a signal on its inputs was launched, is decided above
// it.  Each case here is wrong if modules are looked at one by one.

// Two clock pins.  Whether r2 crosses depends on what is tied to them.
module two_clk (input logic clk1, input logic clk2, input logic d, input logic en, output logic q);
    logic r1, r2;
    always_ff @(posedge clk1) r1 <= d;
    always_ff @(posedge clk2) r2 <= r1;
    assign q = r2 & en;
endmodule

// A clock divider, a clock gate and a clock buffer, each in its own module.
module clk_div (input logic clk, output logic clk_o);
    logic t;
    always_ff @(posedge clk) t <= ~t;
    assign clk_o = t;
endmodule

module clk_gate (input logic clk, input logic en, output logic gclk);
    logic en_l;
    always_latch if (!clk) en_l = en;
    assign gclk = clk & en_l;
endmodule

module clk_buf (input logic i, output logic o);
    assign o = i;
endmodule

// The clock goes down two levels before it reaches a flop.
module deep_leaf (input logic clk, input logic d, output logic q);
    always_ff @(posedge clk) q <= d;
endmodule

module deep_mid (input logic clk, input logic d, output logic q);
    logic c;
    clk_buf u_buf (.i(clk), .o(c));
    deep_leaf u_leaf (.clk(c), .d(d), .q(q));
endmodule

// A launching flop in one module ...
module tx (input logic clk, input logic d, output logic q);
    always_ff @(posedge clk) q <= d;
endmodule

// ... the same, but with logic after the flop ...
module tx_logic (input logic clk, input logic d, input logic en, output logic q);
    logic r;
    always_ff @(posedge clk) r <= d;
    assign q = r & en;
endmodule

// ... and two flops back to back in another.  Not named as a synchronizer:
// it is legal only if what reaches `d` comes straight from a flop.
module rx (input logic clk, input logic d, output logic q);
    logic s1;
    always_ff @(posedge clk) begin
        s1 <= d;
        q  <= s1;
    end
endmodule

// One more level around tx and rx.
module tx_wrap (input logic clk, input logic d, output logic q);
    tx u_tx (.clk(clk), .d(d), .q(q));
endmodule

module rx_wrap (input logic clk, input logic d, output logic q);
    rx u_rx (.clk(clk), .d(d), .q(q));
endmodule

module cdc_design (
    input  logic       clk_a,
    input  logic       clk_b,
    input  logic       en,
    input  logic [7:0] d,
    output logic [11:0] y
);
    logic a_q;
    always_ff @(posedge clk_a) a_q <= d[0];
    logic en_b;
    always_ff @(posedge clk_b) en_b <= en;

    // fine: both clock pins of the instance are the same clock
    two_clk u_same (.clk1(clk_a), .clk2(clk_a), .d(d[1]), .en(en), .q(y[0]));

    // CDC 1: the same module with two different clocks.  Two instances, one
    // finding that says so.
    two_clk u_diff1 (.clk1(clk_a), .clk2(clk_b), .d(d[2]), .en(en_b), .q(y[1]));
    two_clk u_diff2 (.clk1(clk_a), .clk2(clk_b), .d(d[3]), .en(en_b), .q(y[2]));

    // fine: a clock divided in another module is still clk_a
    logic clk_a_div, v_q;
    clk_div u_div (.clk(clk_a), .clk_o(clk_a_div));
    always_ff @(posedge clk_a_div) v_q <= a_q;
    assign y[3] = v_q;

    // fine: a clock gated in another module is still clk_a
    logic clk_a_gated, g_q;
    clk_gate u_gate (.clk(clk_a), .en(en), .gclk(clk_a_gated));
    always_ff @(posedge clk_a_gated) g_q <= a_q;
    assign y[4] = g_q;

    // fine: clk_a reaches a flop two levels down, through a buffer module
    deep_mid u_deep (.clk(clk_a), .d(a_q), .q(y[5]));

    // fine: a flop in one module, two flops back to back in another
    logic t1;
    tx u_tx1 (.clk(clk_a), .d(d[4]), .q(t1));
    rx u_rx1 (.clk(clk_b), .d(t1), .q(y[6]));

    // fine: the same, with a wrapper around each side
    logic t2;
    tx_wrap u_txw (.clk(clk_a), .d(d[5]), .q(t2));
    rx_wrap u_rxw (.clk(clk_b), .d(t2), .q(y[7]));

    // CDC 2: logic in the parent between the launching flop and the two flops
    logic t3;
    tx u_tx3 (.clk(clk_a), .d(d[6]), .q(t3));
    rx u_rx3 (.clk(clk_b), .d(t3 ^ a_q), .q(y[8]));

    // CDC 3: logic inside the launching module, after its flop
    logic t4;
    tx_logic u_tx4 (.clk(clk_a), .d(d[7]), .en(en), .q(t4));
    rx u_rx4 (.clk(clk_b), .d(t4), .q(y[9]));

    // fine: a clock that goes through a buffer module and back is one clock
    logic clk_b_buf, w_q;
    clk_buf u_cbuf (.i(clk_b), .o(clk_b_buf));
    always_ff @(posedge clk_b_buf) w_q <= en_b;
    assign y[10] = w_q;
    assign y[11] = 1'b0;
endmodule
