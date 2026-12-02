// Vectors that are only partly driven or partly used.
module slices (
    input  logic [7:0] a,
    input  logic [7:0] b,
    input  logic       spare_in,     // unused: never read
    output logic [7:0] y,
    output logic       no_drv_out    // undriven: output with no driver
);
    logic [7:0] half;                // undriven [7:4]: only the low nibble is assigned
    logic [7:0] dead;                // unused [7:0]: computed and dropped
    logic [7:0] part;                // unused [7:2]: only [1:0] is read
    logic       floating;            // unused: not connected to anything
    (* keep *) logic kept;           // driven, never read, but marked keep: no finding

    assign half[3:0] = a[3:0];
    assign y         = half + b;
    assign dead      = a & b;
    assign part      = a ^ b;
    assign kept      = a[0];

    logic [1:0] low;                 // fine
    assign low = part[1:0];
    logic unused_sum;                // never read, but named *unused*: no finding
    assign unused_sum = ^low;
endmodule
