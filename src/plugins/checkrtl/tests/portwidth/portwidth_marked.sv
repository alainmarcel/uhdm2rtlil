// The UHDM frontend marks what it resized: `uhdm_ports_marked` on the
// module and `uhdm_port_resized` on the instance.  (Set here by hand, in
// portwidth_marked.ys, so the test does not depend on the frontend.)
module pw_child (
    input  logic [3:0]  s,
    input  logic [15:0] offset,
    input  logic [7:0]  big,
    output logic [7:0]  y
);
    assign y = {s, s} ^ offset[7:0] ^ big;
endmodule

module portwidth_marked (
    input  logic [2:0]  sx,
    input  logic [4:0]  x,
    input  logic [15:0] w16,
    output logic [3:0]  y4
);
    // s: 3 bits into 4 (marked).  offset: explicit padding (not marked).
    // big: 16 bits into 8 (marked, truncated).  y: 4 bits from 8 (marked).
    pw_child u_mixed (.s(sx), .offset({11'b0, x}), .big(w16), .y(y4));
endmodule
