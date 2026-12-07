// An asynchronous reset through logic: of two registers (rstglitch), and of
// one register and inputs or of inputs only (rstglitch with -all, kind gated).
module rstgated (
    input  logic       clk, arst_n, por_n, test_mode, a, b,
    input  logic [4:0] d,
    output logic [4:0] q
);
  logic [1:0] rs;
  always_ff @(posedge clk or negedge arst_n)
    if (!arst_n) rs <= 2'b00; else rs <= {rs[0], 1'b1};
  logic rst_n_sync;
  assign rst_n_sync = rs[1];
  logic fa, fb;
  always_ff @(posedge clk) begin fa <= a; fb <= b; end
  // 0: from the synchronizer, inverted twice: clean
  logic n0, clr0_n;
  assign n0 = ~rst_n_sync;
  assign clr0_n = ~n0;
  always_ff @(posedge clk or negedge clr0_n)
    if (!clr0_n) q[0] <= 1'b0; else q[0] <= d[0];
  // 1: from two registers: reported by default
  logic clr1_n;
  assign clr1_n = ~(fa & fb);
  always_ff @(posedge clk or negedge clr1_n)
    if (!clr1_n) q[1] <= 1'b0; else q[1] <= d[1];
  // 2: from the synchronizer and an input: with -all
  logic clr2_n;
  assign clr2_n = rst_n_sync | test_mode;
  always_ff @(posedge clk or negedge clr2_n)
    if (!clr2_n) q[2] <= 1'b0; else q[2] <= d[2];
  // 3: from two inputs: with -all
  logic clr3_n;
  assign clr3_n = arst_n & por_n;
  always_ff @(posedge clk or negedge clr3_n)
    if (!clr3_n) q[3] <= 1'b0; else q[3] <= d[3];
  // 4: one input: clean
  always_ff @(posedge clk or negedge por_n)
    if (!por_n) q[4] <= 1'b0; else q[4] <= d[4];
endmodule
