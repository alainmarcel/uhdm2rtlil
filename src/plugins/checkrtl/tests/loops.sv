// Combinational loops, and things that look like one but are not.
module comb_buf (input logic i, output logic o);
    assign o = ~i;
endmodule

module reg_buf (input logic clk, input logic i, output logic o);
    always_ff @(posedge clk) o <= i;
endmodule

// A child that is itself a wrapper around a combinational child.
module comb_wrap (input logic i, output logic o);
    logic mid;
    comb_buf u_inner (.i(i), .o(mid));
    assign o = mid;
endmodule

module loops (
    input  logic       clk,
    input  logic       en,
    input  logic [3:0] d,
    output logic [3:0] y
);
    // LOOP 1: two continuous assignments feeding each other
    logic a, b;
    assign a = b ^ d[0];
    assign b = ~a;

    // LOOP 2: a combinational block that reads what it writes
    logic [3:0] acc;
    always_comb acc = acc + d;

    // LOOP 3: one independent loop per bit of a bus, reported once
    logic [3:0] v, w;
    assign v = ~w;
    assign w = v & d;

    // LOOP 4: through a combinational child module
    logic hx, hy;
    comb_buf u_comb (.i(hx), .o(hy));
    assign hx = hy & en;

    // not a loop: the feedback goes through a register in the child
    logic rx, ry;
    reg_buf u_reg (.clk(clk), .i(rx), .o(ry));
    assign rx = ry ^ en;

    // not a loop: a register that feeds its own next value
    logic [3:0] cnt, cnt_n;
    always_comb begin
        cnt_n = cnt;
        if (en) cnt_n = cnt + 4'd1;
    end
    always_ff @(posedge clk) cnt <= cnt_n;

    // not a loop: a latch (the old value is kept when en is low)
    logic [3:0] lat;
    always_latch if (en) lat = d;

    // not a loop: each bit depends on the bit below it, never on itself
    logic [3:0] chain;
    assign chain = {chain[2:0], d[3]} & d;

    // LOOP 5: a flip-flop whose output gates its own asynchronous reset
    logic aq, arst;
    assign arst = aq & en;
    always_ff @(posedge clk or posedge arst)
        if (arst) aq <= 1'b0;
        else      aq <= d[1];

    // not a loop: an ordinary asynchronous reset
    logic bq;
    always_ff @(posedge clk or negedge en)
        if (!en) bq <= 1'b0;
        else     bq <= ~bq;

    // LOOP 6: through a condition: s is assigned under `if (t)`, t is s
    logic s, t;
    always_comb begin
        s = 1'b0;
        if (t) s = d[2];
    end
    assign t = s | en;

    // LOOP 7: through two levels of hierarchy
    logic wx, wy;
    comb_wrap u_wrap (.i(wx), .o(wy));
    assign wx = wy ^ d[3];

    // not a loop: pm[1] reads pm[idx], and idx is a wire tied to 0, so it
    // reads pm[0].  The selector covers all of pm only on paper.
    logic [3:0] pm;
    logic [1:0] idx;
    assign idx     = 2'd0;
    assign pm[0]   = d[0];
    assign pm[1]   = pm[idx];
    assign pm[3:2] = d[3:2];

    assign y = {a, hy, ry, aq} ^ acc ^ v ^ cnt ^ lat ^ chain ^ {bq, s, wy, 1'b0} ^ pm;
endmodule
