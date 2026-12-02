// Combinational loops that close through module instances.
module inv (input logic i, output logic o);
    assign o = ~i;
endmodule

module dff (input logic clk, input logic i, output logic o);
    always_ff @(posedge clk) o <= i;
endmodule

// One combinational output and one registered output from the same input.
module split (input logic clk, input logic i, output logic comb_o, output logic reg_o);
    assign comb_o = ~i;
    always_ff @(posedge clk) reg_o <= i;
endmodule

// Two independent paths: a -> x and b -> y.
module twopath (input logic a, input logic b, output logic x, output logic y);
    assign x = ~a;
    assign y = ~b;
endmodule

module pass #(parameter int W = 1) (input logic [W-1:0] i, output logic [W-1:0] o);
    assign o = i;
endmodule

module wrap (input logic i, output logic o);
    logic m;
    inv u (.i(i), .o(m));
    assign o = m;
endmodule

module loop_hier (
    input  logic       clk,
    input  logic       en,
    input  logic [3:0] d,
    output logic [7:0] y
);
    // LOOP 1: through one combinational child
    logic a1, b1;
    inv u1 (.i(a1), .o(b1));
    assign a1 = b1 & en;

    // LOOP 2: through two levels of hierarchy
    logic a2, b2;
    wrap u2 (.i(a2), .o(b2));
    assign a2 = b2 ^ d[0];

    // LOOP 3: a ring of three inverters built by a generate loop
    logic [2:0] ring;
    for (genvar g = 0; g < 3; g++) begin : gen_ring
        inv u (.i(ring[g]), .o(ring[(g + 1) % 3]));
    end

    // LOOP 4: through the COMBINATIONAL output of a child that also has a
    // registered one
    logic a4, c4, r4;
    split u4 (.clk(clk), .i(a4), .comb_o(c4), .reg_o(r4));
    assign a4 = c4 | d[1];

    // LOOP 5: through a parameterized child, on a 4-bit bus
    logic [3:0] a5, b5;
    pass #(.W(4)) u5 (.i(a5), .o(b5));
    assign a5 = b5 ^ d;

    // not a loop: through a registered child
    logic a6, b6;
    dff u6 (.clk(clk), .i(a6), .o(b6));
    assign a6 = ~b6;

    // not a loop: only the REGISTERED output of `split` is fed back
    logic a7, c7, r7;
    split u7 (.clk(clk), .i(a7), .comb_o(c7), .reg_o(r7));
    assign a7 = r7 ^ d[2];

    // not a loop: x feeds b, but y does not depend on a
    logic a8, x8, y8;
    twopath u8 (.a(a8), .b(x8), .x(x8), .y(y8));
    assign a8 = d[3];

    assign y = {b1, b2, ring[0], c4, b6, c7, y8, r4} ^ {4'd0, b5};
endmodule
