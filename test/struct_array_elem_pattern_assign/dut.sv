// An assignment pattern written to one ELEMENT of an unpacked array of
// all-logic structs (Surelog: an array_net).  The reader found no struct type
// for `p[k]` and packed the pattern as an ARRAY literal under the array's
// ascending [0:N-1] range: the first field went to the LSB and the struct came
// out reversed.  wireguard-fpga lkup_route_mem builds its priority tree this
// way (`pick[k] = '{hit: .., idx: .., act: ..}`) and read every `.hit` from
// the wrong bit.  Named, positional and generate-loop forms.
module dut (input logic x, input logic [2:0] y, input logic [3:0] hv, input logic [11:0] acts,
            output logic [5:0] o_named, o_pos, o_comb,
            output logic hit, output logic [1:0] idx, output logic [2:0] act);
  typedef struct packed { logic h; logic [1:0] i; logic [2:0] a; } pick_t;
  pick_t p [3];
  assign p[0] = '{h: x, i: 2'd1, a: y};
  assign p[1] = '{x, 2'd2, y};
  always_comb p[2] = '{h: x, i: 2'd3, a: y};
  assign o_named = p[0];
  assign o_pos   = p[1];
  assign o_comb  = p[2];

  pick_t pick [7];
  for (genvar k = 0; k < 4; k++) begin : g_leaf
    assign pick[3+k] = '{h: hv[k], i: 2'(k), a: acts[3*k +: 3]};
  end
  for (genvar n = 0; n < 3; n++) begin : g_pick
    assign pick[n] = pick[2*n+1].h ? pick[2*n+1] : pick[2*n+2];
  end
  assign hit = pick[0].h;
  assign idx = pick[0].i;
  assign act = pick[0].a;
endmodule
