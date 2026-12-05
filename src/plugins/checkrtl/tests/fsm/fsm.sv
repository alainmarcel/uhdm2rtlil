// State machines: states that cannot be reached, states nothing handles,
// states that are never left, no reset.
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

    // FSM 4 (deadlock): once in D_HALT nothing but the reset leaves it
    typedef enum logic [1:0] {D_IDLE = 2'd0, D_RUN = 2'd1, D_HALT = 2'd2} d_t;
    d_t d_q, d_d;
    always_comb begin
        d_d = d_q;
        case (d_q)
            D_IDLE:  if (go)   d_d = D_RUN;
            D_RUN:   if (stop) d_d = D_HALT;
            D_HALT:            d_d = D_HALT;
            default:           d_d = D_IDLE;
        endcase
    end
    always_ff @(posedge clk or negedge rst_n)
        if (!rst_n) d_q <= D_IDLE;
        else        d_q <= d_d;

    // FSM 5 (unreachable): 2 and 3 are assigned, but only from one another;
    // nothing that starts at 0 gets there
    logic [1:0] e_q;
    always_ff @(posedge clk or negedge rst_n)
        if (!rst_n) e_q <= 2'd0;
        else
            case (e_q)
                2'd0: if (go)   e_q <= 2'd1;
                2'd1: if (stop) e_q <= 2'd0;
                2'd2:           e_q <= 2'd3;
                2'd3:           e_q <= 2'd2;
            endcase

    // FSM 6 (noreset): no reset, no initial value
    logic [1:0] f_q;
    always_ff @(posedge clk)
        case (f_q)
            2'd0: if (go)   f_q <= 2'd1;
            2'd1: if (stop) f_q <= 2'd2;
            2'd2:           f_q <= 2'd0;
            default:        f_q <= 2'd0;
        endcase

    // fine: a synchronous reset, tested with `if (state == S)`, and a state
    // left only when an input says so
    logic [1:0] g_q;
    always_ff @(posedge clk)
        if (!rst_n) g_q <= 2'd0;
        else if (g_q == 2'd0) begin
            if (go) g_q <= 2'd1;
        end else if (g_q == 2'd1) begin
            if (stop) g_q <= 2'd2;
        end else
            g_q <= 2'd0;

    // fine: the next state goes through a variable with a default
    logic [1:0] h_q, h_d;
    always_comb begin
        h_d = 2'd0;
        case (h_q)
            2'd0: if (go) h_d = 2'd1;
            2'd1: h_d = stop ? 2'd2 : 2'd1;
            2'd2: ;
            default: ;
        endcase
    end
    always_ff @(posedge clk or negedge rst_n)
        if (!rst_n) h_q <= 2'd0;
        else        h_q <= h_d;

    // fine: the state is also decoded as an index, one comparison per value
    // (what `table[state]` becomes): the five values that are never assigned
    // are not missing states
    logic [2:0] t_q;
    always_ff @(posedge clk or negedge rst_n)
        if (!rst_n) t_q <= 3'd0;
        else case (t_q)
            3'd0: if (go) t_q <= 3'd1;
            3'd1: if (stop) t_q <= 3'd2;
            default: t_q <= 3'd0;
        endcase
    wire [7:0] t_hit = {t_q == 3'd7, t_q == 3'd6, t_q == 3'd5, t_q == 3'd4,
                        t_q == 3'd3, t_q == 3'd2, t_q == 3'd1, t_q == 3'd0};
    wire [3:0] t_y = {t_hit[7] | t_hit[3], t_hit[6] | t_hit[2], t_hit[5] | t_hit[1], t_hit[4] | t_hit[0]};

    assign y = {^cnt ^ (d_q == D_HALT) ^ e_q[1] ^ f_q[1] ^ g_q[1] ^ h_q[1] ^ (^t_y), c_q == 2'd2, b_q[1], a_q == A_DONE};
endmodule
