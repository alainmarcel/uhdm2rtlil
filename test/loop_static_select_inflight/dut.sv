// Two constant part-select writes to one variable inside a comb `for` loop,
// read later in the SAME iteration (verilog-pcie pcie_us_if_cc's seg_cc_hdr,
// #2085).  Since #1746 a static select inside a loop keeps its LHS node, and
// the per-name dedup kept only the FIRST select: the second one's in-flight
// value was lost, so iteration 0 read `hdr[7:4]` from the wire's final value
// (iteration 1's).
module dut(input [15:0] d, input [1:0] sel, output reg [15:0] out);
  integer seg;
  reg [7:0] hdr;
  always @* begin
    out = 0;
    for (seg = 0; seg < 2; seg = seg + 1) begin
      hdr[3:0] = d[seg*8 +: 4];
      hdr[7:4] = d[seg*8+4 +: 4] ^ 4'h5;
      if (sel[seg])
        out[seg*8 +: 8] = hdr;
      else
        out[seg*8 +: 8] = ~hdr;
    end
  end
endmodule
