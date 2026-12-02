// Clock domain crossings: illegal ones, and legal synchronizers.

// A synchronizer module: trusted because its name contains `_sync`.
module two_ff_sync (input logic clk, input logic d, output logic q);
    logic m;
    always_ff @(posedge clk) begin
        m <= d;
        q <= m;
    end
endmodule

// NOT a synchronizer by structure (one flop, then logic), and not by name.
// It is accepted only when the whitelist names it.
module handshake_cell (input logic clk, input logic d, input logic en, output logic q);
    logic m;
    always_ff @(posedge clk) m <= d;
    assign q = m & en;
endmodule

// An ordinary block that registers its input once and uses it.
module consumer (input logic clk, input logic d, input logic en, output logic q);
    logic r;
    always_ff @(posedge clk) r <= d;
    assign q = r ^ en;
endmodule

module cdc (
    input  logic       clk_a,
    input  logic       clk_b,
    input  logic       rst_n,
    input  logic       en,
    input  logic       sel,
    input  logic [3:0] d,
    output logic [15:0] y
);
    // ---- launching registers, clock clk_a
    logic       a_q, a_q2;
    logic [3:0] a_bus;
    always_ff @(posedge clk_a) begin
        a_q   <= d[0];
        a_q2  <= d[1];
        a_bus <= d;
    end

    // signals of the clk_b domain used as enables / selects below
    logic en_b, sel_b;
    always_ff @(posedge clk_b) begin
        en_b  <= en;
        sel_b <= sel;
    end

    // CDC 1: one flop only, its output is used by logic at once
    logic b1;
    always_ff @(posedge clk_b) b1 <= a_q;
    wire  y1 = b1 & en_b;

    // CDC 2: combinational logic before the capturing flop
    logic b2, b2_s;
    always_ff @(posedge clk_b) begin
        b2   <= a_q & a_q2;
        b2_s <= b2;
    end

    // CDC 3: the crossing signal is used as a condition
    logic b3, b3_s;
    always_ff @(posedge clk_b) begin
        if (a_q) b3 <= en_b;
        b3_s <= b3;
    end

    // CDC 4: a bus captured by one rank of flops (one finding for the bus)
    logic [3:0] b_bus;
    always_ff @(posedge clk_b) b_bus <= a_bus;

    // CDC 5: enters an instance that captures it with one flop
    logic y5;
    consumer u_consumer (.clk(clk_b), .d(a_q2), .en(en_b), .q(y5));

    // CDC 6: a choice between two crossing signals
    logic b6, b6_s;
    always_ff @(posedge clk_b) begin
        b6   <= sel_b ? a_q : a_q2;
        b6_s <= b6;
    end

    // CDC 7 without the whitelist, fine with it
    logic y7;
    handshake_cell u_hs (.clk(clk_b), .d(a_q), .en(en_b), .q(y7));

    // fine: two flops back to back
    logic s1, s2;
    always_ff @(posedge clk_b) begin
        s1 <= a_q;
        s2 <= s1;
    end

    // fine: three flops back to back, with an asynchronous reset
    logic t1, t2, t3;
    always_ff @(posedge clk_b or negedge rst_n)
        if (!rst_n) begin
            t1 <= 1'b0;
            t2 <= 1'b0;
            t3 <= 1'b0;
        end else begin
            t1 <= a_q2;
            t2 <= t1;
            t3 <= t2;
        end

    // fine: a synchronizer module
    logic u_q;
    two_ff_sync u_sync (.clk(clk_b), .d(a_q), .q(u_q));

    // fine: same domain
    logic a_r;
    always_ff @(posedge clk_a) a_r <= a_q ^ a_q2;

    // fine: a gated clock is the domain of the clock it gates
    logic gate_en, gclk, g_q;
    always_latch if (!clk_a) gate_en = a_q2;
    assign gclk = clk_a & gate_en;
    always_ff @(posedge gclk) g_q <= a_q;

    // fine: a divided clock is synchronous to the clock that divides it
    logic div, v_q;
    always_ff @(posedge clk_a) div <= ~div;
    always_ff @(posedge div) v_q <= a_q;

    assign y = {y1, b2_s, b3_s, y5, b6_s, y7, s2, t3, u_q, a_r, g_q, v_q} ^ {12'd0, b_bus};
endmodule
