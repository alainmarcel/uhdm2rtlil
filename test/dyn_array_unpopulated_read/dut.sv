// LRM 7.4.6 / 7.10.1: a read from a dynamic array or queue at an index it
// does not hold returns the element type's default -- 0 for a 2-state
// element, X for a 4-state one.  These arrays are never allocated, assigned
// or pushed to, so every read is out of bounds.  The reader used to fail with
// "Could not find wire 'd' for bit select" (Icarus ivtest sv_darray_oob_vec2/4,
// sv_queue_oob_vec2/4).
module dut(input logic [7:0] a, output logic [7:0] y2, y4, z2, z4, s,
           output int zi);
  bit   [7:0] d2[];
  logic [7:0] d4[];
  bit   [7:0] q2[$];
  logic [7:0] q4[$];
  int         qi[$];
  always_comb begin
    y2 = d2[1];
    y4 = d4[1];
    z2 = q2[0];
    z4 = q4[3];
    zi = qi[2];
    s  = a ^ d2[3];   // keeps the co-sim from being vacuous
  end
endmodule
