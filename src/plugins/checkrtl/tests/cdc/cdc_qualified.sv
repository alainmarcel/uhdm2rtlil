// The multi-cycle path formulation (Cummings, SNUG 2008, section 5.6): a bus
// crosses with no synchronizer, and the register that takes it is enabled by
// a signal synchronized from the clock of the bus.
module cdc_qualified (
    input  logic       clk_a,
    input  logic       clk_b,
    input  logic       rst_n,
    input  logic       send,
    input  logic       b_en,
    input  logic [7:0] d,
    output logic [7:0] y_pulse,
    output logic [7:0] y_fsm,
    output logic [7:0] y_bad,
    output logic [7:0] y_free
);
    logic [7:0] a_data;
    logic       a_toggle;
    always_ff @(posedge clk_a or negedge rst_n)
        if (!rst_n) begin
            a_data   <= '0;
            a_toggle <= 1'b0;
        end else if (send) begin
            a_data   <= d;
            a_toggle <= ~a_toggle;
        end

    // the toggle, synchronized, and its edge
    logic b_q1, b_q2, b_q3;
    always_ff @(posedge clk_b or negedge rst_n)
        if (!rst_n) {b_q3, b_q2, b_q1} <= '0;
        else        {b_q3, b_q2, b_q1} <= {b_q2, b_q1, a_toggle};
    wire b_load = b_q3 ^ b_q2;

    // fine: loaded on the synchronized pulse
    always_ff @(posedge clk_b or negedge rst_n)
        if (!rst_n)      y_pulse <= '0;
        else if (b_load) y_pulse <= a_data;

    // fine: the pulse goes through a register of clk_b first
    logic b_valid;
    always_ff @(posedge clk_b or negedge rst_n)
        if (!rst_n) b_valid <= 1'b0;
        else        b_valid <= b_load;
    always_ff @(posedge clk_b or negedge rst_n)
        if (!rst_n)       y_fsm <= '0;
        else if (b_valid) y_fsm <= a_data;

    // CROSSING 1: the enable has nothing to do with clk_a
    always_ff @(posedge clk_b or negedge rst_n)
        if (!rst_n)    y_bad <= '0;
        else if (b_en) y_bad <= a_data;

    // CROSSING 2: no enable at all
    always_ff @(posedge clk_b) y_free <= a_data;
endmodule
