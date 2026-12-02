// A variable written and then read inside one process.  The frontend forwards
// the value, so RTLIL has no reader of the wire itself.
module intermediate (
    input  logic       clk,
    input  logic [7:0] a,
    input  logic [7:0] b,
    output logic [7:0] y,
    output logic [7:0] q
);
    logic [7:0] t;                   // fine: used by the next statement
    logic [7:0] acc;                 // fine: same, in a clocked process
    logic [7:0] lost;                // never read, but a combinational variable: only with -all
    logic [7:0] stale;               // unused: a register nobody reads

    always_comb begin
        t    = a + b;
        y    = t ^ 8'h55;
        lost = a - b;
    end
    always_ff @(posedge clk) begin
        acc = a & b;
        q  <= acc + 8'd1;
        stale <= a | b;
    end
endmodule
