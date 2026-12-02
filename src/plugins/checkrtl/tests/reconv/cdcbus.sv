// A bus crossing clock domains with one synchronizer per bit.
module cdcbus (
    input  logic       clk_a,
    input  logic       clk_b,
    input  logic [3:0] d,
    output logic [7:0] y
);
    logic [3:0] a_cnt, a_gray;
    logic       a_flag;
    always_ff @(posedge clk_a) begin
        a_cnt  <= d;
        a_gray <= d ^ (d >> 1);
        a_flag <= d[0];
    end

    // two flops per bit
    logic [3:0] cnt_m, cnt_s, gray_m, gray_s;
    logic       flag_m, flag_s;
    always_ff @(posedge clk_b) begin
        cnt_m  <= a_cnt;
        cnt_s  <= cnt_m;
        gray_m <= a_gray;
        gray_s <= gray_m;
        flag_m <= a_flag;
        flag_s <= flag_m;
    end

    // CDCBUS 1: the synchronized bits are compared as a number
    always_ff @(posedge clk_b) y[0] <= (cnt_s == 4'd9);

    // CDCBUS 2: the same for the Gray-coded bus.  It IS safe, but only the
    // encoding says so; the designer waives it.
    always_ff @(posedge clk_b) y[1] <= (gray_s == 4'd3);

    // fine: the bus is passed on as a bus, no bit meets another
    always_ff @(posedge clk_b) y[5:2] <= cnt_s;

    // fine: a single bit
    always_ff @(posedge clk_b) y[6] <= ~flag_s;

    assign y[7] = 1'b0;
endmodule
