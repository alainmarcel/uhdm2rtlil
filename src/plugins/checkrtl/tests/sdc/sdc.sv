// A design with a test mode, and its constraint file.
//
//  * The reset of `q` is `rst_n`, or `scan_rst_n` when `test_en`: two
//    sources, unless the constraints hold `test_en` at 0.
//  * The clock of `r` is `clk`, or `scan_clk` when `test_en`, selected in an
//    always block: the same, through a process.
//  * `s` captures in `clk` a signal of `clk_b` only when `test_en`: a
//    crossing that does not exist in mission mode.
//  * `u` captures in `clk` a signal of `clk_b`: a crossing in every mode.
//  * `div` is `clk_b` divided by two.
//  * `clk_b` has no create_clock in sdc.sdc; `d[0]` has one and is no clock.
module rst_mux (input logic a, input logic b, input logic sel, output logic y);
    assign y = sel ? b : a;
endmodule

module sdc (
    input  logic       clk,
    input  logic       clk_b,
    input  logic       scan_clk,
    input  logic       rst_n,
    input  logic       scan_rst_n,
    input  logic       test_en,
    input  logic [3:0] d,
    output logic [3:0] q,
    output logic       r,
    output logic       s,
    output logic       t,
    output logic       u,
    output logic       w
);
    logic rst_int_n;
    rst_mux u_rst_mux (.a(rst_n), .b(scan_rst_n), .sel(test_en), .y(rst_int_n));

    always_ff @(posedge clk or negedge rst_int_n)
        if (!rst_int_n) q <= '0;
        else            q <= d;

    logic clk_int;
    always_comb
        if (test_en) clk_int = scan_clk;
        else         clk_int = clk;
    always_ff @(posedge clk_int) r <= d[0];

    logic b_q;
    always_ff @(posedge clk_b) b_q <= d[1];
    always_ff @(posedge clk_b) t <= b_q;

    // only observed in test mode
    always_ff @(posedge clk) s <= test_en & b_q;

    // a real crossing from clk_b to clk, with no synchronizer
    always_ff @(posedge clk) u <= b_q;

    // a clock divided from clk_b
    logic div;
    always_ff @(posedge clk_b) div <= ~div;
    always_ff @(posedge div) w <= d[2];
endmodule
