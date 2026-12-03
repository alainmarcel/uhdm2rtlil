// A for-loop variable whose value nothing reads after its loops is not
// written by the process (issue #1742): a module-level `integer i` looped
// over by two always_ff blocks was a register with two drivers, and a
// `for (integer k ...)` declared in a case arm became a module wire assigned
// in that arm only -- a latch.
module dut (input logic clk, input logic [1:0] sel, input logic [3:0] d,
            output logic [3:0] q, r, output logic [5:0] o);
  integer i;
  always_ff @(posedge clk) for (i = 0; i < 4; i = i + 1) q[i] <= d[3-i];
  always_ff @(posedge clk) for (i = 0; i < 4; i = i + 1) r[i] <= d[i];

  typedef struct packed { logic valid; logic [1:0] tag; } ent_s;
  ent_s [1:0] e;
  assign o = e;
  always_comb begin
    e = '0;
    case (sel)
      2'd0: for (integer k = 0; k < 2; k++) begin e[k].valid = d[k]; e[k].tag = 2'b0; end
      2'd1: for (integer k = 0; k < 2; k++) begin e[k].valid = 1'b1; e[k].tag = {2{d[k]}}; end
      default: ;
    endcase
  end
endmodule
