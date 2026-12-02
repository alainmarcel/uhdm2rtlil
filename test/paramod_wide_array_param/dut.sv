// Two instances of one module that differ ONLY in an unpacked `int` array
// parameter.  The $paramod name encoded the folded array with as_int(),
// which keeps only element [0] -- 0 for both -- so the instances shared ONE
// module, built at whichever width was imported first: the 3-bit router
// below got the 1-bit router's my_cord_i.  (black-parrot bp_multicore:
// bsg_wormhole_router's cord_markers_pos_p, mem_fwd_link_o diverged.)
module router #(parameter dims_p = 2, parameter cord_dims_p = dims_p,
                parameter int cord_markers_pos_p[cord_dims_p:0] = '{5, 4, 0})
  (input  [cord_markers_pos_p[dims_p]-1:0] my_cord_i,
   output [cord_markers_pos_p[dims_p]-1:0] o);
  assign o = my_cord_i;
endmodule

module dut (input [7:0] a, input [7:0] b, output [7:0] oa, output [7:0] ob);
  localparam int pos1[2:0] = '{1, 1, 0};
  localparam int pos3[2:0] = '{3, 3, 0};
  wire [0:0] rb;
  wire [2:0] ra;
  router #(.dims_p(1), .cord_dims_p(2), .cord_markers_pos_p(pos1))
    r1 (.my_cord_i(b[0:0]), .o(rb));
  router #(.dims_p(1), .cord_dims_p(2), .cord_markers_pos_p(pos3))
    r3 (.my_cord_i(a[2:0]), .o(ra));
  assign oa = 8'(ra);
  assign ob = 8'(rb);
endmodule
