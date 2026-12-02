// Combinational loops that close through an ASYNCHRONOUS control of a flop.
// In RTLIL before `proc` the reset is just another edge-triggered rule of the
// process, so these are invisible unless the check recognises the control.
module loop_async (
    input  logic       clk,
    input  logic       rst_n,
    input  logic       en,
    input  logic [3:0] d,
    output logic [7:0] y
);
    // LOOP 1: active-high async reset driven from the flop's own output
    logic q1, arst1;
    assign arst1 = q1 & en;
    always_ff @(posedge clk or posedge arst1)
        if (arst1) q1 <= 1'b0;
        else       q1 <= d[0];

    // LOOP 2: active-low async reset, tested as `!r`
    logic q2, arst2_n;
    assign arst2_n = ~(q2 & en);
    always_ff @(posedge clk or negedge arst2_n)
        if (!arst2_n) q2 <= 1'b0;
        else          q2 <= d[1];

    // LOOP 3: reset tested as `r == 1'b1`
    logic q3, arst3;
    assign arst3 = q3 ^ en;
    always_ff @(posedge clk or posedge arst3)
        if (arst3 == 1'b1) q3 <= 1'b0;
        else               q3 <= d[2];

    // LOOP 4: async reset AND async set; the loop is through the set, which
    // the body tests second
    logic q4, aset4;
    assign aset4 = ~q4 & en;
    always_ff @(posedge clk or negedge rst_n or posedge aset4)
        if (!rst_n)     q4 <= 1'b0;
        else if (aset4) q4 <= 1'b1;
        else            q4 <= d[3];

    // LOOP 5: a 4-bit register whose reset is a reduction of its own value
    logic [3:0] q5;
    logic       arst5;
    assign arst5 = &q5;
    always_ff @(posedge clk or posedge arst5)
        if (arst5) q5 <= 4'd0;
        else       q5 <= q5 + 4'd1;

    // not a loop: an ordinary async reset from a pin
    logic q6;
    always_ff @(posedge clk or negedge rst_n)
        if (!rst_n) q6 <= 1'b0;
        else        q6 <= ~q6;

    // not a loop: a SYNCHRONOUS clear derived from the flop's own output
    logic q7;
    always_ff @(posedge clk)
        if (q7 & en) q7 <= 1'b0;
        else         q7 <= d[0];

    // not a loop: the async reset comes from ANOTHER flop
    logic q8, q9;
    always_ff @(posedge clk or negedge rst_n)
        if (!rst_n) q8 <= 1'b0;
        else        q8 <= d[1];
    always_ff @(posedge clk or posedge q8)
        if (q8) q9 <= 1'b0;
        else    q9 <= d[2];

    assign y = {q1, q2, q3, q4, q6, q7, q8, q9} ^ {4'd0, q5};
endmodule
