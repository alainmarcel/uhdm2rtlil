// A task output whose ACTUAL is a field of a dynamically indexed packed struct
// array (`wr(d[ptr].data, d[ptr].be, ...)`, CVA6 hpdcache_wbuf's
// wbuf_data_write).  The copy-back used to assign the $shiftx READ of d[ptr]:
// the result never reached `d`, and that read wire had two drivers (#1840).
module dut (
  input  logic        clk, rst_n, w,
  input  logic [1:0]  ptr,
  input  logic [7:0]  nd,
  input  logic        nb,
  output logic [35:0] o
);
  typedef struct packed { logic [7:0] data; logic be; } entry_t;
  entry_t [3:0] q, d;
  task automatic wr(output logic [7:0] rd, output logic rb,
                    input logic [7:0] od, input logic ob,
                    input logic [7:0] n, input logic b);
    rd = b ? n : od;
    rb = ob | b;
  endtask
  always_comb begin
    d = q;
    if (w) wr(d[ptr].data, d[ptr].be, q[ptr].data, q[ptr].be, nd, nb);
  end
  always_ff @(posedge clk or negedge rst_n)
    if (!rst_n) q <= '0;
    else        q <= d;
  assign o = q;
endmodule
