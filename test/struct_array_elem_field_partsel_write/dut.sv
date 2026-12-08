// `arr[k].field[a +: w]` and `arr[k].field[hi:lo]` on an unpacked struct array
// stored per element (wireguard-fpga lkup_egress beat_buf): the select was
// unresolved, sized 1 bit, and the always_ff temp of the WHOLE element was
// created 1 bit wide.
module dut (input logic clk, input logic b, input logic [7:0] v, 
            input logic [127:0] d, output logic [7:0] o, output logic [144:0] q);
  typedef struct packed {
    logic [127:0] data;
    logic [15:0]  keep;
    logic         last;
  } buf_beat_t;
  localparam int TTL_BEAT = 1;
  buf_beat_t beat_buf [4];
  always_ff @(posedge clk) begin
    beat_buf[0].data <= d;
    if (b) beat_buf[TTL_BEAT].data[8 * 22 % 16 +: 8] <= v;
    if (b) beat_buf[2].data[23:16] <= ~v;
  end
  assign o = beat_buf[TTL_BEAT].data[8 * 22 % 16 +: 8];
  assign q = beat_buf[2];
endmodule
