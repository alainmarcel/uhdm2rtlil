// A small hierarchy with one finding of several module-level rules in each
// of four modules: what `-mt` runs in parallel.  The report must not depend
// on the number of threads.
module leaf_a (input logic clk, input logic [3:0] d, output logic [3:0] q);
    logic unused_a;
    assign unused_a = d[0];
    always_ff @(posedge clk) q <= d;
endmodule

module leaf_b (input logic en, input logic [3:0] d, output logic [3:0] q);
    always_comb
        if (en) q = d;       // latch
endmodule

module leaf_c (input logic [3:0] d, output logic [3:0] q);
    logic [3:0] loop;
    assign loop = loop ^ d;  // combinational loop
    assign q = loop;
endmodule

module mid (input logic clk, input logic en, input logic [3:0] d, output logic [3:0] q);
    logic [3:0] a, b, c, undriven_m;
    leaf_a u_a (.clk(clk), .d(d), .q(a));
    leaf_b u_b (.en(en), .d(a), .q(b));
    leaf_c u_c (.d(b), .q(c));
    assign q = c ^ undriven_m;
endmodule

module mt (input logic clk, input logic en, input logic [3:0] d, output logic [3:0] q0, q1);
    mid u_m0 (.clk(clk), .en(en), .d(d),  .q(q0));
    mid u_m1 (.clk(clk), .en(en), .d(q0), .q(q1));
endmodule
