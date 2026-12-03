// The three-edge rule (Cummings, SNUG 2008, section 4): a signal that goes
// through a synchronizer into a slower clock is seen for sure only when it
// is held for 1.5 periods of that clock, or until it is acknowledged.
module cdcpulse (
    input  logic clk_fast,   // period 2
    input  logic clk_slow,   // period 10
    input  logic clk_mid,    // period 7
    input  logic req,
    output logic y_open, y_ack, y_up, y_mid
);
    logic f_pulse, f_req, f_cfg;
    always_ff @(posedge clk_fast) f_pulse <= req;

    // FINDING: fast to slow, nothing comes back
    logic s_q1;
    always_ff @(posedge clk_mid) {y_open, s_q1} <= {s_q1, f_pulse};

    // fine: slow to fast
    logic s_flag, u_q1;
    always_ff @(posedge clk_slow) s_flag <= req;
    always_ff @(posedge clk_fast) {y_up, u_q1} <= {u_q1, s_flag};

    // fine: fast to slow with an acknowledge synchronized back (and the
    // slow to fast above is the other direction of the same two clocks)
    logic a_q1;
    always_ff @(posedge clk_fast) f_req <= req & ~y_up;
    always_ff @(posedge clk_slow) {y_ack, a_q1} <= {a_q1, f_req};

    // FINDING: 7 to 10 is not 1.5 times slower either way
    logic m_flag, m_q1;
    always_ff @(posedge clk_mid) m_flag <= y_open;
    always_ff @(posedge clk_slow) {y_mid, m_q1} <= {m_q1, m_flag};
endmodule
