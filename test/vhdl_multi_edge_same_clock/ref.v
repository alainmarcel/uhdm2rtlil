// What `ghdl -r` computes for dut.vhd: the second edge `if` overrides the
// first.  GHDL's synthesis is wrong for this shape (issue1235), so this
// reference is hand-written.
module vhdl_multi_edge_same_clock(input clk, ce, valid, input [3:0] d,
                                  input [1:0] e, output reg got,
                                  output reg [3:0] q);
  always @(posedge clk) begin
    got <= ce & valid;
    q <= ce ? {d[3:2], e} : d;
  end
endmodule
