// Drivers and readers that live inside processes (no `proc` has run).
module process (
    input  logic       clk,
    input  logic       rst,
    input  logic [1:0] sel,
    input  logic [7:0] d,
    output logic [7:0] q
);
    logic [7:0] stage;               // fine: written in one process, read in another
    logic [7:0] shadow;              // unused: registered, never read
    logic [7:0] mask;                // undriven: read in a process, never assigned
    logic       mode;                // undriven: only a case selector
    logic [3:0] nib;                 // undriven [3:2]: the process assigns [1:0] only

    always_comb begin
        stage = d;
        case (sel)
            2'd0: stage = d & mask;
            2'd1: stage = {4'b0, nib};
            default: if (mode) stage = ~d;
        endcase
    end

    always_comb nib[1:0] = d[1:0];

    always_ff @(posedge clk) begin
        if (rst) q <= '0;
        else     q <= stage;
        shadow <= d;
    end
endmodule
