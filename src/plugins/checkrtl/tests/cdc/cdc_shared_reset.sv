// A crossing between two registers that have the SAME asynchronous reset.
// The reset is a condition of what the capturing register takes
// (`if (!rst_n) ... else q <= d`), and it also reaches the output of the
// launching register: that output is still data, not a test of the reset.
module cdc_shared_reset (
    input  logic       clk_a,
    input  logic       clk_b,
    input  logic       rst_n,
    input  logic       send,
    input  logic [3:0] d,
    output logic [3:0] y_bad,
    output logic       y_ok
);
    logic [3:0] a_data;
    logic       a_flag;
    always_ff @(posedge clk_a or negedge rst_n)
        if (!rst_n) begin
            a_data <= '0;
            a_flag <= 1'b0;
        end else if (send) begin
            a_data <= d;
            a_flag <= ~a_flag;
        end

    // CROSSING: one flop, used directly
    always_ff @(posedge clk_b or negedge rst_n)
        if (!rst_n) y_bad <= '0;
        else        y_bad <= a_data;

    // fine: two flops back to back, same reset
    logic b_q1;
    always_ff @(posedge clk_b or negedge rst_n)
        if (!rst_n) {y_ok, b_q1} <= '0;
        else        {y_ok, b_q1} <= {b_q1, a_flag};
endmodule
