// Logic that can have no effect.
module leaf (input logic [3:0] a, output logic [3:0] y);
    assign y = a + 4'd1;
endmodule

// passes its input on, so what it feeds decides whether it is used
module pass (input logic [3:0] a, output logic [3:0] y);
    leaf u_leaf (.a(a), .y(y));
endmodule

module dead (
    input  logic       clk,
    input  logic [1:0] sel,
    input  logic [3:0] d,
    output logic [3:0] y,
    output logic [3:0] z
);
    // fine: reaches an output
    leaf u_used (.a(d), .y(y));

    // DEAD 1 (instance): its output goes to a wire nothing reads
    logic [3:0] nowhere;
    leaf u_dead (.a(d), .y(nowhere));

    // DEAD 2 and 3 (instance): a chain that ends in a register nothing
    // reads.  u_chain is dead, and so is the u_leaf inside pass... which is
    // one module, used once: reported in `pass` too.
    logic [3:0] mid, sink;
    pass u_chain (.a(d), .y(mid));
    always_ff @(posedge clk) sink <= mid;

    // DEAD 4 (case): the second 2'd1 can never be taken
    always_comb
        case (sel)
            2'd0:    z = d;
            2'd1:    z = ~d;
            2'd1:    z = 4'hf;
            default: z = 4'h0;
        endcase
endmodule
