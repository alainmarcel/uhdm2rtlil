// Reconvergence: signals synchronized separately, then combined.

module bit_sync (input logic clk, input logic d, output logic q);
    logic m;
    always_ff @(posedge clk) begin
        m <= d;
        q <= m;
    end
endmodule

module reconv (
    input  logic       clk_a,
    input  logic       clk_b,
    input  logic       clk_c,
    input  logic [3:0] d,
    output logic [5:0] y
);
    // launching registers
    logic a1, a2, a3, a4;
    logic [1:0] a_bus;
    always_ff @(posedge clk_a) begin
        a1 <= d[0];
        a2 <= d[1];
        a3 <= d[2];
        a4 <= d[3];
        a_bus <= d[1:0];
    end
    logic c1;
    always_ff @(posedge clk_c) c1 <= d[0];

    // RECONV 1: two flop-pair synchronizers, then an AND
    logic s1m, s1, s2m, s2;
    always_ff @(posedge clk_b) begin
        s1m <= a1;
        s1  <= s1m;
        s2m <= a2;
        s2  <= s2m;
    end
    always_ff @(posedge clk_b) y[0] <= s1 & s2;

    // RECONV 2: two synchronizer instances, combined in this module
    logic t3, t4;
    bit_sync u_s3 (.clk(clk_b), .d(a3), .q(t3));
    bit_sync u_s4 (.clk(clk_b), .d(a4), .q(t4));
    always_ff @(posedge clk_b) y[1] <= t3 ^ t4;

    // fine: one synchronized signal, used with signals of its new domain
    logic b_en;
    always_ff @(posedge clk_b) b_en <= d[3];
    always_ff @(posedge clk_b) y[2] <= s1 & b_en;

    // fine: two synchronized signals from two DIFFERENT source domains
    logic u1;
    bit_sync u_sc (.clk(clk_b), .d(c1), .q(u1));
    always_ff @(posedge clk_b) y[3] <= t3 | u1;

    // fine: the bits of a bus synchronized one by one and kept as a bus
    logic [1:0] bus_m, bus_s;
    always_ff @(posedge clk_b) begin
        bus_m <= a_bus;
        bus_s <= bus_m;
    end
    always_ff @(posedge clk_b) y[5:4] <= bus_s;
endmodule
