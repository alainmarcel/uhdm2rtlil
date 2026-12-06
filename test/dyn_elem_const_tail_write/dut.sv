// A write through a DYNAMIC first index and a CONSTANT tail (an unrolled
// loop variable) into an unpacked array expanded to per-element wires: CVA6
// cva6_icache / wt_dcache_mem tag_mirror / vld_mirror (issue #1840).
module dut #(parameter int NUM_WORDS=4, SET_ASSOC=2, TAG_WIDTH=3)
  (input logic clk_i, rst_ni, vld_we, input logic [SET_ASSOC-1:0] vld_req, vld_wdata,
   input logic [$clog2(NUM_WORDS)-1:0] vld_addr, input logic [TAG_WIDTH-1:0] cl_tag_q,
   input logic [$clog2(NUM_WORDS)-1:0] raddr, input logic rway,
   output logic [TAG_WIDTH-1:0] tag_o, output logic vld_o);
  logic [SET_ASSOC-1:0] vld_mirror[NUM_WORDS-1:0];
  logic [TAG_WIDTH-1:0] tag_mirror[NUM_WORDS-1:0][SET_ASSOC-1:0];
  always_ff @(posedge clk_i or negedge rst_ni) begin : p_mirror
    if (!rst_ni) begin
      vld_mirror <= '{default: '0};
      tag_mirror <= '{default: '0};
    end else begin
      for (int i = 0; i < SET_ASSOC; i++) begin
        if (vld_req[i] & vld_we) begin
          vld_mirror[vld_addr][i] <= vld_wdata[i];
          tag_mirror[vld_addr][i] <= cl_tag_q;
        end
      end
    end
  end
  assign tag_o = tag_mirror[raddr][rway];
  assign vld_o = vld_mirror[raddr][rway];
endmodule
