// Registers that cannot change.
module stuck (
    input  logic       clk,
    input  logic       rst_n,
    input  logic       set,
    input  logic       clr,
    input  logic [3:0] d,
    output logic [6:0] y
);
    // STUCK 1 (constant): reset to 0, and nothing else ever assigned
    logic a;
    always_ff @(posedge clk or negedge rst_n)
        if (!rst_n) a <= 1'b0;

    // STUCK 2 (constant): the same constant on every path
    logic b;
    always_ff @(posedge clk or negedge rst_n)
        if (!rst_n)   b <= 1'b1;
        else if (set) b <= 1'b1;

    // STUCK 3 (hold): only ever its own value
    logic c;
    always_ff @(posedge clk) c <= c;

    // STUCK 4 (constant): two bits of a wider register
    logic [3:0] e;
    always_ff @(posedge clk or negedge rst_n)
        if (!rst_n) e <= 4'b0000;
        else        e <= {2'b00, d[1:0]};

    // fine: a flag that is set and cleared
    logic f;
    always_ff @(posedge clk or negedge rst_n)
        if (!rst_n)   f <= 1'b0;
        else if (set) f <= 1'b1;
        else if (clr) f <= 1'b0;

    // fine: a sticky flag, 0 at reset and 1 once set
    logic s;
    always_ff @(posedge clk or negedge rst_n)
        if (!rst_n)   s <= 1'b0;
        else if (set) s <= 1'b1;

    // fine: ordinary data
    logic g;
    always_ff @(posedge clk) g <= d[3];

    assign y = {g, s, f, |e, c, b, a};
endmodule
