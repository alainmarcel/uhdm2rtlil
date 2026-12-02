// Waivers: by attribute on the signal, and by a JSON file.
module waivers (
    input  logic       clk_a,
    input  logic       clk_b,
    input  logic [3:0] d,
    input  logic       spare_in,                       // unused: waived by the JSON file
    output logic [3:0] y,
    output logic       open_out                        // undriven: not waived
);
    (* checkrtl_waive = "unused" *) logic [3:0] dbg;   // unused: waived by attribute
    logic [3:0] dropped;                               // unused: not waived
    (* checkrtl_waive *) logic status;                 // unused: waived for every rule

    logic [3:0] a_q;
    always_ff @(posedge clk_a) a_q <= d;

    // a crossing the designer accepts (waived by the JSON file) ...
    logic [3:0] quasi_static;
    always_ff @(posedge clk_b) quasi_static <= a_q;
    // ... and one that is not
    logic [3:0] leak;
    always_ff @(posedge clk_b) leak <= a_q;

    assign dbg     = a_q ^ d;
    assign dropped = a_q & d;
    assign status  = ^a_q;
    assign y       = quasi_static ^ leak;
endmodule
