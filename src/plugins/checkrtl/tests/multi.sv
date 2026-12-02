// Signals with more than one driver, and signals that only look that way.
// (Verilog-2001 style on purpose: `logic` driven twice is an error in
// SystemVerilog, and a frontend may refuse it before any check runs.)
module mbuf (input wire i, output wire o);
    assign o = ~i;
endmodule

module multi (
    input  wire       clk,
    input  wire       rst_n,
    input  wire       en1,
    input  wire       en2,
    input  wire [31:0] d,
    input  wire       pin_in,
    inout  wire       pad,
    output wire [7:0] y
);
    // MULTI 1: two continuous assignments
    wire a;
    assign a = d[0];
    assign a = d[1];

    // MULTI 2: two always blocks writing the same variable
    reg b;
    always @(*) b = d[2];
    always @(*) b = d[3] & en1;

    // MULTI 3: a clocked block and a combinational block
    reg c;
    always @(posedge clk) c <= d[4];
    always @(*) if (en1) c = d[5];

    // MULTI 4: two instance outputs tied together
    wire e;
    mbuf u1 (.i(d[6]), .o(e));
    mbuf u2 (.i(d[7]), .o(e));

    // MULTI 5: the module drives one of its own inputs
    assign pin_in = d[8];

    // MULTI 6: two assignments that overlap on bits [3:2] only
    wire [5:0] v;
    assign v[3:0] = d[12:9];
    assign v[5:2] = d[16:13];

    // MULTI 7: a constant and a signal
    wire k;
    assign k = 1'b0;
    assign k = d[17];

    // fine: the same constant given twice (an initializer and an assignment)
    wire [1:0] same = 2'b10;
    assign same = 2'b10;

    // fine: one block, a default and a conditional override
    reg f;
    always @(*) begin
        f = 1'b0;
        if (en1) f = d[18];
    end

    // fine: one flop with an asynchronous reset
    reg g;
    always @(posedge clk or negedge rst_n)
        if (!rst_n) g <= 1'b0;
        else        g <= d[19];

    // fine: two blocks writing different bits of one vector
    reg [3:0] h;
    always @(*) h[1:0] = d[21:20];
    always @(posedge clk) h[3:2] <= d[23:22];

    // fine: a tri-state bus with two drivers
    wire bus;
    assign bus = en1 ? d[24] : 1'bz;
    assign bus = en2 ? d[25] : 1'bz;

    // fine: an inout port driven from inside
    assign pad = en1 ? d[26] : 1'bz;

    // fine: every bit assigned once by a generate loop
    wire [3:0] w;
    genvar i;
    generate
        for (i = 0; i < 4; i = i + 1) begin : gen_w
            assign w[i] = d[27 + i] ^ en2;
        end
    endgenerate

    assign y = {a, b, c, e, k, f, g, bus} ^ {2'b0, v} ^ {4'b0, h} ^ {4'b0, w} ^ {7'b0, pin_in} ^ {7'b0, pad} ^ {6'b0, same};
endmodule
