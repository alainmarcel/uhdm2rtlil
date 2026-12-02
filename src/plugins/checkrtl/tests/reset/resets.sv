// Resets of every nature, for the reset report of phase 3.
module resets (
    input  logic       clk,
    input  logic       arst_n,  // asynchronous, active low
    input  logic       arst,    // asynchronous, active high
    input  logic       srst,    // synchronous, active high
    input  logic       srst_n,  // synchronous, active low
    input  logic [6:0] d,
    output logic [6:0] q
);
    always_ff @(posedge clk or negedge arst_n)
        if (!arst_n) q[1:0] <= 2'b00;
        else         q[1:0] <= d[1:0];

    always_ff @(posedge clk or posedge arst)
        if (arst) q[2] <= 1'b0;
        else      q[2] <= d[2];

    always_ff @(posedge clk)
        if (srst) q[3] <= 1'b0;
        else      q[3] <= d[3];

    always_ff @(posedge clk)
        if (!srst_n) q[4] <= 1'b1;
        else         q[4] <= d[4];

    // no reset
    always_ff @(posedge clk) q[5] <= d[5];

    // a clear computed from a register is not `arst`, which resets that
    // register: it is reported under its own name
    logic start;
    always_ff @(posedge clk or posedge arst)
        if (arst) start <= 1'b0;
        else      start <= d[0];
    always_ff @(posedge clk or posedge arst)
        if (arst)       q[6] <= 1'b0;
        else if (start) q[6] <= 1'b0;
        else            q[6] <= d[6];
endmodule
