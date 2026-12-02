// Power domains: outputs of a switchable domain and their isolation.
module core (input logic clk, input logic [3:0] d, output logic [3:0] a, output logic [3:0] b,
             output logic [3:0] c, output logic [3:0] loop);
    always_ff @(posedge clk) begin
        a <= d;
        b <= ~d;
        c <= d + 4'd1;
        loop <= d;
    end
endmodule

// an isolation cell: clamps to 0 when iso is high
module clamp_iso (input logic iso, input logic [3:0] d, output logic [3:0] q);
    assign q = iso ? 4'h0 : d;
endmodule

// passes the signal on to its own logic
module user (input logic clk, input logic [3:0] x, output logic [3:0] y);
    always_ff @(posedge clk) y <= x ^ 4'h5;
endmodule

module power (
    input  logic       clk,
    input  logic       iso,
    input  logic [3:0] d,
    output logic [3:0] ya,
    output logic [3:0] yb,
    output logic [3:0] yc
);
    logic [3:0] a, b, c, loop, a_iso;
    core u_core (.clk(clk), .d(d & loop), .a(a), .b(b), .c(c), .loop(loop));

    // fine: isolated before use
    clamp_iso u_iso (.iso(iso), .d(a), .q(a_iso));
    assign ya = a_iso;

    // POWER 1: straight to an output of the design
    assign yb = b;

    // POWER 2: into another module's logic, two levels down the wire
    logic [3:0] c_w;
    assign c_w = c;
    user u_user (.clk(clk), .x(c_w), .y(yc));

    // POWER 3: `loop` is used by the AND that feeds the core back: that AND
    // is outside the domain
endmodule
