// Bit accuracy: which bits of a vector really depend on which.
module loop_bits (
    input  logic       en,
    input  logic [1:0] sel,
    input  logic [7:0] d,
    output logic [7:0] y
);
    // LOOP 1: two halves of one vector feeding each other
    logic [7:0] r1;
    assign r1[3:0] = r1[7:4] ^ d[3:0];
    assign r1[7:4] = r1[3:0] & d[7:4];

    // LOOP 2: only bit 5 loops; the other bits of the vector are fine
    logic [7:0] r2;
    assign r2[4:0] = d[4:0];
    assign r2[5]   = ~r2[5] & en;
    assign r2[7:6] = d[7:6];

    // LOOP 3: an adder that reads its own result
    logic [3:0] r3;
    assign r3 = r3 + d[3:0];

    // LOOP 4: a select with a RUNTIME index reads every bit of the vector,
    // including the one it assigns
    logic [3:0] r4;
    assign r4[0]   = d[0];
    assign r4[1]   = r4[sel];
    assign r4[3:2] = d[3:2];

    // not a loop: each bit depends on the bit below it
    logic [7:0] c5;
    assign c5 = {c5[6:0], d[0]} & d;

    // not a loop: the high half reads the low half only
    logic [7:0] r6;
    assign r6[3:0] = d[3:0];
    assign r6[7:4] = r6[3:0] ^ d[7:4];

    // not a loop: the same select as LOOP 4, but the index is a wire tied to
    // a constant, so it reads bit 0
    logic [3:0] r7;
    logic [1:0] idx7;
    assign idx7    = 2'd0;
    assign r7[0]   = d[0];
    assign r7[1]   = r7[idx7];
    assign r7[3:2] = d[3:2];

    // not a loop: a mux whose select is tied off, so the feedback arm is dead
    logic       r8, pick8;
    assign pick8 = 1'b0;
    assign r8    = pick8 ? ~r8 : d[1];

    // not a loop: a constant shift moves bits, it does not mix them.  The
    // high half of sh9 is the low half of r9.
    logic [7:0] r9, sh9;
    assign sh9     = r9 << 4;
    assign r9[3:0] = d[3:0];
    assign r9[7:4] = sh9[7:4];

    // LOOP 5: the same with the shift the other way is a self-assignment:
    // the low half of (r10 >> 4) is the high half of r10.  (After `proc` this
    // is wiring with no cell left, and the net simply has no driver.)
    logic [7:0] r10, sh10;
    assign sh10     = r10 >> 4;
    assign r10[3:0] = d[3:0];
    assign r10[7:4] = sh10[3:0];

    assign y = r1 ^ r2 ^ {4'd0, r3} ^ {4'd0, r4} ^ c5 ^ r6 ^ {4'd0, r7} ^ {7'd0, r8} ^ r9 ^ r10;
endmodule
