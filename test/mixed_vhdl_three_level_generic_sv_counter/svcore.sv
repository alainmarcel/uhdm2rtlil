// SV core: loadable up/down counter with terminal-count flag.
module cnt_core #(parameter int W = 4, parameter int STEP = 1)
  (input  logic         clk, rst, en, up, ld,
   input  logic [W-1:0] d,
   output logic [W-1:0] q,
   output logic         tc);
  always_ff @(posedge clk)
    if (rst)     q <= '0;
    else if (ld) q <= d;
    else if (en) q <= up ? q + W'(STEP) : q - W'(STEP);
  assign tc = up ? (q == '1) : (q == '0);
endmodule
