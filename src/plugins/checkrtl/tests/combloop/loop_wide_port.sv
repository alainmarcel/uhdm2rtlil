// A register bank behind one wide port, the way a generated register block
// takes its inputs: the reset is one bit of the port, the data the others.
// The outputs depend on the reset bit with no clock edge in between, and on
// no other bit of the port.  The parent feeds the outputs back into the data
// bits, through the registers: that is not a loop.  (It was reported as one
// when the port was too wide for its bits to be told apart.)
module loop_wide_port_regs #(parameter int N = 15000) (
    input  logic         clk,
    input  logic [N:0]   in,     // in[N]: reset, active low; in[N-1:0]: data
    output logic [N-1:0] q
);
    // one register per bit, each in its own block, as a generator writes them
    for (genvar i = 0; i < N; i++) begin : g_bit
        always_ff @(posedge clk or negedge in[N])
            if (!in[N]) q[i] <= 1'b0;
            else        q[i] <= in[i];
    end
endmodule

module loop_wide_port #(parameter int N = 15000) (
    input  logic clk,
    input  logic rst_n,
    input  logic d,
    output logic y
);
    logic [N-1:0] q;
    loop_wide_port_regs #(.N(N)) u_regs (.clk(clk), .in({rst_n, q[N-2:0] | {(N-1){d}}, d}), .q(q));
    assign y = q[N-1];
endmodule
