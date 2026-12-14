// `g[2][d[1:0]]`: the index of a select within an array element is itself a
// part-select of ANOTHER signal.  It was taken as the SLICE [1:0] of the
// element (a 2-bit read, bit 0 kept by the assignment; a write landed on
// bits [1:0]), and a memory read dropped a dynamic bit index / `+:` base
// altogether.  `m` is a $mem (dynamic element writes), `g` per-element
// registers.
module var_select_index_part_select(input clk, input [3:0] d, input [1:0] a,
                                    output [3:0] q, output [1:0] r, output s,
                                    output [1:0] t, output u, output [1:0] v);
  logic [3:0] m [0:3];
  logic [3:0] g [0:3];
  always_ff @(posedge clk) begin
    m[a] <= d;
    m[1][3:2] <= d[1:0];
    g[0] <= d;
    g[1] <= g[0];
    g[2] <= g[1] ^ {a, a};
    g[3] <= g[2];
    g[3][d[3:2]] <= a[0];
  end
  assign q = m[a] ^ g[3];
  assign r = m[a][3:2];
  assign s = m[2][d[1:0]] ^ g[2][a[1:0]];
  assign t = m[a][d[0] +: 2];
  assign u = g[2][d[1:0]];
  assign v = g[1][d[0] +: 2];
endmodule
