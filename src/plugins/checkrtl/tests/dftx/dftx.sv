// Unknown values a flip-flop captures in test, with and without a bypass
// that the test mode pin `tm` switches in.
(* blackbox *)
module analog (input logic en, output logic [3:0] level);
endmodule
module ram (input logic clk, we, input logic [3:0] wa, ra, input logic [7:0] wd, output logic [7:0] rd);
  logic [7:0] mem [16];
  always_ff @(posedge clk) if (we) mem[wa] <= wd;
  assign rd = mem[ra];
endmodule
module dftx (input logic clk, we, tm, en, input logic [3:0] wa, ra, input logic [7:0] wd,
             output logic [7:0] q_mem, q_mem_tm, output logic [3:0] q_bb, q_bb_tm,
             output logic q_und, q_x, q_ok);
  logic [7:0] rd;
  logic [3:0] level;
  logic       nothing;                       // no driver
  logic       pick;
  ram    u_ram (.clk, .we, .wa, .ra, .wd, .rd);
  analog u_ana (.en, .level);
  always_comb
    case (ra[1:0])
      2'd0: pick = wd[0];
      2'd1: pick = wd[1];
      default: pick = 1'bx;                  // an x the RTL assigns
    endcase
  always_ff @(posedge clk) begin
    q_mem    <= rd ^ wd;                     // memory output, no bypass
    q_mem_tm <= tm ? wd : rd;                // ... bypassed in test mode
    q_bb     <= level;                       // black box output, no bypass
    q_bb_tm  <= level & {4{~tm}};            // ... forced in test mode
    q_und    <= nothing & en;
    q_x      <= pick;
    q_ok     <= en ^ we;
  end
endmodule
