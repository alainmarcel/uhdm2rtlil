// Issue #1778 (b): a field of a packed-struct array element written with a
// dynamic index in always_ff (`ht_q[idx].tail <= nxt`, RSD Gshare phtQueue)
// was registered through a fabricated read aux: empty sync, the write a
// combinational self-loop.  The whole array must be the register.
module dut (input logic clk, input logic [1:0] idx, input logic [1:0] nxt, output logic [1:0] o, output logic [1:0] t);
  typedef struct packed { logic [1:0] head; logic [1:0] tail; } ht_t;
  ht_t [3:0] ht_q;
  always_ff @(posedge clk) begin
    ht_q[idx].tail <= nxt;

  end
  assign o = ht_q[idx].head;
  assign t = ht_q[idx].tail;   // read back what the always_ff wrote
endmodule
