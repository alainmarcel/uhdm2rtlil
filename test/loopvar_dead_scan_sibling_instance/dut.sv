// The always_latch loop variables `k` / `l` are read only inside their own
// loops, so they are dead after them and must get no `$0\k` (proc_dlatch
// rejects an always_latch variable that is not a latch).  Deciding that
// scans the module for other reads of `k`; for an ELABORATED (paramod)
// instance the scan climbed through Instance() pointers into the enclosing
// design and found `sib`'s unrelated `k` -- pulpissimo fc_subsystem's
// hwpe_ctrl_regfile_latch vs cv32e40p hwloop_regs (#1821).
module latch_rf #(parameter int NUM_WORDS = 2, parameter int NUM_BYTE = 2) (
  input  logic [NUM_WORDS-1:0][NUM_BYTE-1:0] en,
  input  logic [NUM_BYTE-1:0][7:0]           wdata,
  output logic [NUM_WORDS-1:0][NUM_BYTE-1:0][7:0] mem
);
  int unsigned k;
  int unsigned l;
  always_latch begin
    for (k = 0; k < NUM_WORDS; k++)
      for (l = 0; l < NUM_BYTE; l++)
        if (en[k][l] == 1'b1)
          mem[k][l] = wdata[l];
  end
endmodule

module sib (input logic [3:0] a, output logic [3:0] y);
  logic [3:0] k;
  logic [3:0] l;
  assign k = a + 4'd1;
  assign l = k ^ 4'h5;
  assign y = l;
endmodule

// Nested one level below the top: the scan was confined only at the
// TopModules entries, so it climbed from u_rf into `mid` and down into sib.
module mid (
  input  logic [2:0][1:0]       en,
  input  logic [1:0][7:0]       wdata,
  output logic [2:0][1:0][7:0]  mem,
  input  logic [3:0]            a,
  output logic [3:0]            y
);
  sib u_sib (.a(a), .y(y));
  latch_rf #(.NUM_WORDS(3), .NUM_BYTE(2)) u_rf (.en(en), .wdata(wdata), .mem(mem));
endmodule

module dut (
  input  logic [2:0][1:0]       en,
  input  logic [1:0][7:0]       wdata,
  output logic [2:0][1:0][7:0]  mem,
  input  logic [3:0]            a,
  output logic [3:0]            y
);
  mid u_mid (.*);
endmodule
