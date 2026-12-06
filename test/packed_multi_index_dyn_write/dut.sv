// A blocking write to a packed multidimensional array with THREE or more
// indices, one of them dynamic: `d[i][j][cnt] = v` (OpenTitan keymgr_ctrl's
// key_state_d).  The packed-write emitter handled at most two indices, so
// these fell through to the READ path and the value was assigned to the
// $shiftx read wire: two drivers, and `d` never written (#1852).  `k` adds an
// ASCENDING middle dimension and a dynamic index in the middle; `s` indexes
// with a SLICE of another signal (`cntw[1:0]`, keymgr's cnt[EntropyRndWidth-1:0]).
module dut (
  input  logic        clk, rst_n, sel,
  input  logic [1:0]  cnt,
  input  logic [3:0]  cntw,
  input  logic [1:0][7:0] e,
  output logic [1:0][1:0][3:0][7:0] o,
  output logic [1:0][0:3][1:0][3:0] ko,
  output logic [1:0][1:0][3:0][7:0] so
);
  logic [1:0][1:0][3:0][7:0] q, d;
  logic [1:0][0:3][1:0][3:0] kq, k;
  logic [1:0][1:0][3:0][7:0] sq, sd;
  always_comb begin
    d = q;
    unique case (sel)
      1'b1: begin
        for (int i = 0; i < 2; i++)
          for (int j = 0; j < 2; j++)
            d[i][j][cnt] = e[i];
      end
      default: ;
    endcase
    sd = sq;
    unique case (sel)
      1'b1: begin
        for (int i = 0; i < 2; i++)
          for (int j = 0; j < 2; j++)
            sd[i][j][cntw[1:0]] = e[i];
      end
      default: ;
    endcase
    k = kq;
    k[1][cnt][0] = e[0][3:0];
    k[0][cnt][1][cnt] = e[1][0];
  end
  always_ff @(posedge clk)
    if (!rst_n) begin q <= '0; kq <= '0; sq <= '0; end
    else        begin q <= d;  kq <= k;  sq <= sd; end
  assign o = q;
  assign ko = kq;
  assign so = sq;
endmodule
