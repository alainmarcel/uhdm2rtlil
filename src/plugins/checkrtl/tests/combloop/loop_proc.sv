// Combinational loops through procedural code, and procedural code that reads
// its own variables without being a loop.
module loop_proc (
    input  logic       clk,
    input  logic       en,
    input  logic [1:0] sel,
    input  logic [3:0] d,
    output logic [7:0] y
);
    function automatic [3:0] bump(input [3:0] v);
        bump = v + 4'd1;
    endfunction

    // LOOP 1: through an `if` condition
    logic c1, s1;
    always_comb begin
        s1 = 1'b0;
        if (c1) s1 = d[0];
    end
    assign c1 = s1 | en;

    // LOOP 2: through a `case` selector
    logic [1:0] k2;
    logic       s2;
    always_comb
        case (k2)
            2'd0:    s2 = d[0];
            2'd1:    s2 = d[1];
            default: s2 = d[2];
        endcase
    assign k2 = {s2, sel[0]};

    // LOOP 3: through a `case` item value
    logic [1:0] item3;
    logic       s3;
    always_comb begin
        s3 = 1'b0;
        case (sel)
            item3:   s3 = 1'b1;
            default: s3 = d[3];
        endcase
    end
    assign item3 = {s3, en};

    // LOOP 4: two always_comb blocks feeding each other
    logic [3:0] p4, r4;
    always_comb p4 = r4 ^ d;
    always_comb r4 = p4 & {4{en}};

    // LOOP 5: through a function call
    logic [3:0] f5;
    always_comb f5 = bump(f5);

    // not a loop: a block that reads back what it has just written
    logic [3:0] t6, u6;
    always_comb begin
        t6 = d;
        t6 = t6 + 4'd1;
        u6 = t6 ^ {4{en}};
    end

    // not a loop: an accumulator inside a for loop
    logic [2:0] ones7;
    always_comb begin
        ones7 = '0;
        for (int i = 0; i < 4; i++) ones7 = ones7 + {2'b0, d[i]};
    end

    // not a loop: default value, then a conditional override
    logic [3:0] n8, q8;
    always_comb begin
        n8 = q8;
        if (en) n8 = q8 + 4'd1;
    end
    always_ff @(posedge clk) q8 <= n8;

    // not a loop: an incomplete assignment (a latch)
    logic [3:0] l9;
    always_latch if (en) l9 = d;

    // not a loop: a full case, every branch assigns
    logic s10;
    always_comb
        case (sel)
            2'd0:    s10 = d[0];
            2'd1:    s10 = d[1];
            2'd2:    s10 = d[2];
            default: s10 = d[3];
        endcase

    assign y = {s1, s2, s3, s10, p4} ^ {4'd0, f5} ^ {4'd0, u6} ^ {5'd0, ones7} ^ {4'd0, n8} ^ {4'd0, l9};
endmodule
