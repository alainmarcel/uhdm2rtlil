// A design checked against a connectivity specification.
module timer (input logic clk, input logic [3:0] d, output logic irq);
    always_ff @(posedge clk) irq <= &d;
endmodule

module intc (input logic [3:0] irq_in, output logic irq_out);
    assign irq_out = |irq_in;
endmodule

module wrap (input logic scan_en, input logic [3:0] a, output logic [3:0] y);
    logic se;
    assign se = scan_en;
    assign y = se ? 4'h0 : a;
endmodule

module connspec (
    input  logic       clk,
    input  logic       scan_en,
    input  logic [3:0] d,
    input  logic [3:0] secret,
    output logic       irq,
    output logic [3:0] y,
    output logic [3:0] dbg
);
    logic t_irq;
    logic [3:0] lines;
    timer u_timer (.clk(clk), .d(d), .irq(t_irq));
    // the timer interrupt is wired to line 2, not line 3
    assign lines = {1'b0, t_irq, 2'b00};
    intc  u_intc  (.irq_in(lines), .irq_out(irq));
    wrap  u_wrap  (.scan_en(scan_en), .a(d), .y(y));

    // the secret leaks to the debug port through a register
    logic [3:0] hold;
    always_ff @(posedge clk) hold <= secret ^ d;
    assign dbg = hold;
endmodule
