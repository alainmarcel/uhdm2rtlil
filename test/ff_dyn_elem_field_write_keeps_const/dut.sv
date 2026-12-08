// A runtime-index field write `beat_buf[in_beat].data <= d` in an always_ff
// next to constant-index writes of the same elements (wireguard-fpga
// lkup_egress).  It used to hold the NON-selected elements at the REGISTER
// value, overriding the earlier writes of the same block, and with no
// per-element $0 temp it wrote the register itself: one combinational loop
// per bit.
module dut (input logic clk, input logic a, b, c, input logic [1:0] in_beat,
            input logic [127:0] d, input logic [15:0] k, input logic l,
            input logic [95:0] mac, input logic [1:0] rd, output logic [144:0] q);
  typedef struct packed {
    logic [127:0] data;
    logic [15:0]  keep;
    logic         last;
  } buf_beat_t;
  buf_beat_t beat_buf [4];
  always_ff @(posedge clk) begin
    if (a) begin
      beat_buf[0].data <= d;
      beat_buf[0].keep <= k;
      beat_buf[0].last <= l;
    end
    if (b) begin
      beat_buf[0].data[0+:96] <= mac;
    end
    if (c) begin
      beat_buf[in_beat].data <= d;
      beat_buf[in_beat].keep <= k;
      beat_buf[in_beat].last <= l;
    end
  end
  assign q = beat_buf[rd];
endmodule
