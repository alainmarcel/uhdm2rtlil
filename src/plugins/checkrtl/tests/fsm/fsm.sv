// State machines: states that cannot be reached, states nothing handles.
module fsm (
    input  logic       clk,
    input  logic       rst_n,
    input  logic       go,
    input  logic       stop,
    output logic [3:0] y
);
    // FSM 1 (unreachable): state 3 has a case item but is never assigned
    typedef enum logic [1:0] {A_IDLE = 2'd0, A_RUN = 2'd1, A_DONE = 2'd2, A_ERR = 2'd3} a_t;
    a_t a_q, a_d;
    always_comb begin
        a_d = a_q;
        case (a_q)
            A_IDLE: if (go)   a_d = A_RUN;
            A_RUN:  if (stop) a_d = A_DONE;
            A_DONE:           a_d = A_IDLE;
            A_ERR:            a_d = A_IDLE;
        endcase
    end
    always_ff @(posedge clk or negedge rst_n)
        if (!rst_n) a_q <= A_IDLE;
        else        a_q <= a_d;

    // FSM 2 (unhandled): state 2 is entered, no case item handles it, and
    // there is no default
    logic [1:0] b_q;
    always_ff @(posedge clk or negedge rst_n)
        if (!rst_n) b_q <= 2'd0;
        else
            case (b_q)
                2'd0: if (go)   b_q <= 2'd1;
                2'd1: if (stop) b_q <= 2'd2;
            endcase

    // fine: every state assigned and handled
    logic [1:0] c_q;
    always_ff @(posedge clk or negedge rst_n)
        if (!rst_n) c_q <= 2'd0;
        else
            case (c_q)
                2'd0: if (go)   c_q <= 2'd1;
                2'd1: if (stop) c_q <= 2'd2;
                2'd2:           c_q <= 2'd0;
                default:        c_q <= 2'd0;
            endcase

    // fine: a counter is not a state machine
    logic [1:0] cnt;
    always_ff @(posedge clk) cnt <= cnt + 2'd1;

    assign y = {^cnt, c_q == 2'd2, b_q[1], a_q == A_DONE};
endmodule
